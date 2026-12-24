#include "InstrumentDevice.h"
#include "dsp/core/Denormals.h"
#include "dsp/core/Random.h"
#include "sampled/Packs.h"

namespace daw::sampled
{
using namespace instrument;
using dsp::NoteEvent;

namespace
{
constexpr int step = Engine::blockSize;
constexpr int fadeSteps = 32;                           // from one sound to the next
constexpr float mostVibrato = 60, wheelVibrato = 35;    // cents

constexpr dsp::DataInfo dataTable[]
{
    { .id = "sound", .name = "Sound", .kind = dsp::DataInfo::Kind::installed,
      .description = "The recorded instrument it plays, as sound.list lists them.", .example = "core-piano/Concert Grand" },
    { .id = "file", .name = "Own file", .kind = dsp::DataInfo::Kind::file,
      .description = "An SFZ file to play instead of the sound; none goes back to it. SoundFonts go through sound.import first.", .example = "~/Sounds/Kalimba.sfz" }
};
}

/** A sound that was read together with a player for it, so that nothing has to be read twice. */
struct InstrumentDevice::Prepared final : dsp::PreparedData
{
    std::shared_ptr<const SfzSound> sound;              // null for none
    mutable std::unique_ptr<Engine> engine;             // the first device that is given this takes it
};

std::unique_ptr<dsp::Processor> InstrumentDevice::create()  { return std::make_unique<InstrumentDevice>(); }

InstrumentDevice::InstrumentDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = parameterTable[i].defaultValue;
}

InstrumentDevice::~InstrumentDevice() = default;

std::span<const dsp::DataInfo> InstrumentDevice::data() const   { return dataTable; }

std::shared_ptr<const SfzSound> InstrumentDevice::sound() const
{
    const std::scoped_lock hold (loading);
    return playing;
}

//==============================================================================
dsp::DataResult InstrumentDevice::prepareData (std::size_t index, std::string_view text) const
{
    auto prepared = std::make_shared<Prepared>();
    if (text.empty()) return { std::move (prepared) };
    std::string id;

    auto read = [&]() -> Result<SfzSound>
    {
        if (index == soundName)
        {
            // Kept with its pack, because another one with a sound of this name may be added later.
            const auto found = findSound (text);
            if (found) id = found->id;
            return found ? readSfz (found->file, found->folder) : Result<SfzSound> (found.error());
        }

        const std::filesystem::path file (std::u8string (text.begin(), text.end()));
        const auto type = file.extension();
        if (type == ".sf2" || type == ".sf3" || type == ".SF2") return Error { "a SoundFont holds many sounds; sound.import makes a sound pack of it" };

        // Many sounds keep their recordings in a folder next to the one with the SFZ file.
        return readSfz (file, file.parent_path().parent_path());
    }();

    if (! read) return { nullptr, read.error().message };
    prepared->sound = std::make_shared<const SfzSound> (std::move (*read));
    auto loaded = Engine::load (prepared->sound);
    if (! loaded) return { nullptr, loaded.error().message };
    prepared->engine = std::move (*loaded);
    return { std::move (prepared), {}, std::move (id) };
}

void InstrumentDevice::setData (std::size_t index, std::shared_ptr<const dsp::PreparedData> data)
{
    const std::scoped_lock hold (loading);
    chosen[index] = std::static_pointer_cast<const Prepared> (std::move (data));
    const auto& wanted = chosen[soundFile] != nullptr && chosen[soundFile]->sound != nullptr ? chosen[soundFile] : chosen[soundName];
    auto sound = wanted != nullptr ? wanted->sound : nullptr;
    if (sound == playing) return;

    auto loaded = std::make_shared<Loaded>();
    if (sound != nullptr)
    {
        loaded->engine = std::move (wanted->engine);

        // It already played before another file took its place.
        if (loaded->engine == nullptr)
            if (auto again = Engine::load (sound)) loaded->engine = std::move (*again);

        if (loaded->engine != nullptr) loaded->engine->prepare (setup.sampleRate, setup.isOffline, numVoices);
    }

    playing = std::move (sound);
    soundTail = playing == nullptr ? 0.0f : playing->playsToTheEnd ? std::max (10.0f, playing->longestRelease) : playing->longestRelease;
    newest = loaded;
    sounds.publish (std::move (loaded));
}

double InstrumentDevice::tailSeconds() const
{
    return std::clamp (soundTail.load() * values[release], 0.05f, 30.0f);
}

void InstrumentDevice::prepare (const dsp::Setup& s)
{
    const std::scoped_lock hold (loading);
    setup = s;
    numVoices = (int) std::lround (values[voices]);
    if (newest != nullptr && newest->engine != nullptr) newest->engine->prepare (setup.sampleRate, setup.isOffline, numVoices);

    for (auto* smoother : { &leftGain, &rightGain, &brightness }) smoother->prepare (setup.sampleRate, 0.01);
    toneSettings = dsp::Shelf::Settings::highShelf (800, 1, setup.sampleRate);
    reset();
}

void InstrumentDevice::reset()
{
    outgoing.reset();
    fadeLeft = 0;
    if (sounds.update()) current = sounds.latest();

    numKeys = 0;
    held.clear();
    nextId = 1;
    time = 0;
    position = 0;
    left = right = {};
    bend = wheel = sentWheel = 0;
    smoothBend = values[tune];
    for (auto& filter : toneFilters) filter.reset();
    for (auto& filter : offsetFilters) filter.prepare (setup.sampleRate);

    setTargets();
    for (auto* smoother : { &leftGain, &rightGain, &brightness }) smoother->snap (smoother->targetValue());

    if (auto* e = engine())
    {
        e->restart (smoothBend);
        sendControls (true);
    }
}

//==============================================================================
double InstrumentDevice::Key::slideAt (std::int64_t t) const
{
    if (t >= slideStart + slideLength) return to;
    return from + (to - from) * std::max (0.0, (double) (t - slideStart) / (double) slideLength);
}

float InstrumentDevice::cents (const Key& key, int at) const    { return (float) ((key.slideAt (time + at) + key.bend) * 100.0); }

InstrumentDevice::Key* InstrumentDevice::findKey (std::int32_t noteId)
{
    for (std::size_t i = 0; i < numKeys; ++i)
        if (keys[i].noteId == noteId) return &keys[i];

    return nullptr;
}

void InstrumentDevice::removeKey (Key& key)             { key = keys[--numKeys]; }

/** Pan turns one side down, so that a stereo recording stays as it is in the middle. */
void InstrumentDevice::setTargets()
{
    const float gain = values[level] <= parameterTable[level].min ? 0.0f : dsp::dbToGain (values[level]);
    const float side = values[pan] * 0.01f;
    leftGain.setTarget (gain * std::min (1.0f, 1.0f - side));
    rightGain.setTarget (gain * std::min (1.0f, 1.0f + side));
    brightness.setTarget (dsp::dbToGain (values[tone] * (values[tone] < 0 ? 0.24f : 0.12f)));
}

/** The sound's own controls move a little in each step, so that turning one doesn't click. */
void InstrumentDevice::sendControls (bool atOnce)
{
    auto& e = *engine();
    const auto& wanted = e.sound().controls;

    for (std::size_t i = 0; i < std::min (wanted.size(), controls.size()); ++i)
    {
        const float target = std::clamp (wanted[i].start + values[c1 + i] * 0.01f, 0.0f, 1.0f);
        const float now = atOnce ? target : std::clamp (target, controls[i] - 0.05f, controls[i] + 0.05f);
        if (now == controls[i] && ! atOnce) continue;
        controls[i] = now;
        e.setController (wanted[i].number, now, 0);
    }

    if (wheel != sentWheel || (atOnce && wheel != 0)) e.setController (1, wheel, 0);
    sentWheel = wheel;
}

Engine::Shape InstrumentDevice::shape()
{
    // The mod wheel is vibrato on every instrument that has no use of its own for it.
    const float fromWheel = engine()->sound().usesWheel ? 0.0f : wheel * wheelVibrato;
    smoothBend += std::clamp (bend * 100 + values[tune] - smoothBend, -100.0f, 100.0f);

    return { .attackSeconds = values[attack] * 0.001f, .releaseScale = values[release],
             .vibratoCents = std::min (100.0f, values[vibrato] * 0.01f * mostVibrato + fromWheel), .vibratoHertz = values[vibratoRate],
             .cents = smoothBend };
}

void InstrumentDevice::takeNewSound()
{
    if (outgoing || ! sounds.update()) return;
    outgoing = std::move (current);
    current = sounds.latest();
    fadeLeft = outgoing && outgoing->engine != nullptr ? fadeSteps : 0;
    if (fadeLeft == 0) outgoing.reset();

    numKeys = 0;
    held.clear();
    if (auto* e = engine())
    {
        e->restart (smoothBend);
        sendControls (true);
        e->setShape (shape());
    }
}

//==============================================================================
void InstrumentDevice::process (dsp::Block& block)
{
    const dsp::ScopedNoDenormals noDenormals;
    if (position == 0 || engine() == nullptr) takeNewSound();
    std::size_t nextEvent = 0;

    for (int done = 0; done < block.numSamples;)
    {
        const int count = std::min (block.numSamples - done, step - position);

        for (; nextEvent < block.events.size() && block.events[nextEvent].sampleOffset < done + count; ++nextEvent)
            handle (block.events[nextEvent], position + std::max (0, block.events[nextEvent].sampleOffset - done));

        for (int i = 0; i < count; ++i)
        {
            block.left[done + i] += left[(std::size_t) (position + i)];
            block.right[done + i] += right[(std::size_t) (position + i)];
        }

        done += count;
        position += count;
        if (position == step) renderStep();
    }
}

/** Makes what is heard during the next step, from everything that happened during this one. */
void InstrumentDevice::renderStep()
{
    position = 0;
    left = right = {};

    if (auto* e = engine())
    {
        e->setShape (shape());

        if (! e->render (left.data(), right.data()))
        {
            numKeys = 0;
            held.clear();
            sendControls (true);
        }
    }

    if (outgoing)
    {
        outgoing->engine->render (fadingLeft.data(), fadingRight.data());

        for (int i = 0; i < step; ++i)
        {
            const float gain = ((float) fadeLeft - (float) i / step) / fadeSteps;
            left[(std::size_t) i] += fadingLeft[(std::size_t) i] * gain;
            right[(std::size_t) i] += fadingRight[(std::size_t) i] * gain;
        }

        if (--fadeLeft == 0) outgoing.reset();
    }

    setTargets();

    for (std::size_t i = 0; i < (std::size_t) step; ++i)
    {
        toneSettings.high = brightness.next();
        left[i] = (float) toneFilters[0].process (offsetFilters[0].process (left[i]), toneSettings) * leftGain.next();
        right[i] = (float) toneFilters[1].process (offsetFilters[1].process (right[i]), toneSettings) * rightGain.next();
    }

    time += step;
    takeNewSound();
    if (engine() != nullptr) sendControls (false);
}

//==============================================================================
void InstrumentDevice::handle (const NoteEvent& e, int at)
{
    using enum NoteEvent::Type;
    auto* player = engine();
    if (player == nullptr) return;
    auto* key = findKey (e.noteId);

    switch (e.type)
    {
        case on:                noteOn (e, at); break;
        case off:               noteOff (e.noteId, at); break;
        case allOff:            endAll (at); break;
        case pitchBend:         bend = e.bendSemitones; break;
        case wheel:             this->wheel = e.value; break;
        case channelPressure:   player->setPressure (e.value, at); break;
        case timbre:            break;

        case slide:
            if (auto* down = held.find (e.noteId)) down->pitch = e.pitch;
            if (key != nullptr) slideTo (*key, e.pitch + std::lround (values[transpose]) - key->note.key, e.slideSeconds, at);
            break;

        case noteBend:
            held.bend (e);
            if (key != nullptr)
            {
                key->bend = e.bendSemitones;
                const auto left64 = std::max<std::int64_t> (0, key->slideStart + key->slideLength - time - at);
                slideTo (*key, key->to, std::max (0.002f, (float) (left64 / setup.sampleRate)), at);
            }
            break;

        case pressure:
            if (key != nullptr) player->setKeyPressure (key->note.key, e.value, at);
            break;
    }
}

void InstrumentDevice::slideTo (Key& key, double semitones, float seconds, int at)
{
    key.from = key.slideAt (time + at);
    key.to = semitones;
    key.slideStart = time + at;
    key.slideLength = (std::int64_t) (seconds * setup.sampleRate);
    engine()->slide (key.note.id, (float) ((semitones + key.bend) * 100.0), seconds, at);
}

void InstrumentDevice::noteOn (const NoteEvent& e, int at)
{
    if (voicing() == Voicing::poly || held.isEmpty() || numKeys == 0)
    {
        held.press (e);
        return strike (e, at, 0, 0);
    }

    held.press (e);
    auto& last = keys[numKeys - 1];
    const float seconds = values[glideTime] * 0.001f;
    const double target = e.pitch + std::lround (values[transpose]);

    if (voicing() == Voicing::legato)
    {
        last.noteId = e.noteId;
        last.bend = e.bendSemitones;
        return slideTo (last, target - last.note.key, std::max (0.002f, seconds), at);
    }

    const double from = last.note.key + last.slideAt (time + at) - target;
    engine()->cut (last.note.id, at);
    removeKey (last);
    strike (e, at, from, seconds);
}

/** Starts the note `slideFrom` semitones away from its pitch and moves it there. */
void InstrumentDevice::strike (const NoteEvent& e, int at, double slideFrom, float seconds)
{
    if (numKeys == keys.size()) noteOff (keys[0].noteId, at);

    const double pitch = e.pitch + std::lround (values[transpose]);
    const float random = values[humanise] * 0.01f, amount = values[dynamics] * 0.01f;
    const auto number = (std::uint64_t) nextId;
    constexpr float middle = 0.7f;                      // the same with any dynamics

    Key key;
    key.noteId = e.noteId;
    key.bend = e.bendSemitones;
    key.note.id = nextId++;
    key.note.key = std::clamp ((int) std::lround (pitch), 0, 127);
    key.to = key.from = pitch - key.note.key + 0.08 * random * dsp::Random::hash (1, number);
    key.note.velocity = std::clamp (middle + (e.velocity - middle) * amount, 1.0f / 127, 1.0f);
    key.note.gain = dsp::dbToGain (1.5f * random * dsp::Random::hash (2, number));
    key.note.pan = std::clamp (e.pan, -1.0f, 1.0f);
    key.note.skipSeconds = values[start] * 0.001f;

    const bool slides = slideFrom != 0 && seconds > 0;
    if (slides) key.from = key.to + slideFrom;
    key.note.cents = (float) ((key.from + key.bend) * 100.0);
    engine()->start (key.note, at);

    const double target = key.to;
    if (slides) { key.to = key.from; slideTo (key, target, seconds, at); }
    keys[numKeys++] = key;
}

void InstrumentDevice::noteOff (std::int32_t noteId, int at)
{
    held.release (noteId);
    auto* key = findKey (noteId);
    if (key == nullptr) return;

    if (voicing() != Voicing::poly && ! held.isEmpty() && numKeys == 1)
    {
        // Back to the key that is still down, without striking it again.
        const auto& back = held.latest();
        key->noteId = back.noteId;
        key->bend = back.bendSemitones;
        return slideTo (*key, back.pitch + std::lround (values[transpose]) - key->note.key, std::max (0.002f, values[glideTime] * 0.001f), at);
    }

    key->note.cents = cents (*key, at);
    engine()->end (key->note, at);
    removeKey (*key);
}

/** Playback stopped or jumped. Nothing rings on, and the sounds of letting go aren't heard either. */
void InstrumentDevice::endAll (int at)
{
    for (std::size_t i = 0; i < numKeys; ++i)
    {
        keys[i].note.gain = 0;
        engine()->end (keys[i].note, at);
    }

    engine()->cutAll (at);
    numKeys = 0;
    held.clear();
}
}
