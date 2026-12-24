#include "ArpDevice.h"
#include "dsp/control/TempoSync.h"
#include "dsp/core/Random.h"
#include "dsp/devices/CommonParameters.h"
#include <cmath>
#include <limits>

namespace daw::dsp
{
namespace
{
constexpr std::string_view orderNames[] { "Up", "Down", "Up Down", "Down Up", "As Played", "Inwards", "Outwards", "Random", "Shuffle", "Walk" };
constexpr std::string_view restartNames[] { "New Chord", "Song", "Never" };
constexpr std::string_view velocityNames[] { "As Played", "Fixed", "Rising", "Falling" };
enum Restart { onNewChord, withSong };

constexpr int longestRate = noteLengthIndex ("1/1");
constexpr std::span<const std::string_view> rateNames { noteLengthNames.data(), (std::size_t) longestRate + 1 };

constexpr ParameterInfo table[]
{
    common::choice ("order", "Order", orderNames, 0, "The order in which the keys of a chord are played."),
    { .id = "rate", .name = "Rate", .max = (float) longestRate, .defaultValue = (float) noteLengthIndex ("1/16"), .choices = rateNames,
      .description = "The length of a step." },
    common::toggle ("free", "Free", false, "Takes the speed from Speed instead of the song."),
    { .id = "speed", .name = "Speed", .min = 0.5f, .max = 40, .defaultValue = 8, .unit = Unit::hertz, .scale = Scale::logarithmic,
      .description = "Steps in a second when Free is on." },
    { .id = "gate", .name = "Gate", .min = 1, .max = 200, .defaultValue = 80, .unit = Unit::percent, .description = "How much of its step a note lasts; over 100 notes run into each other." },
    { .id = "octaves", .name = "Octaves", .min = 1, .max = 5, .defaultValue = 1, .description = "Over how many octaves the chord is repeated." },
    { .id = "swing", .name = "Swing", .max = 100, .unit = Unit::percent, .description = "Delays every second step, at 100 by half a step." },
    common::toggle ("hold", "Hold", false, "Goes on after the keys are let go, until the next chord."),
    common::choice ("restart", "Restart", restartNames, 0, "When the pattern starts again from its first step."),
    common::choice ("velocity", "Velocity", velocityNames, 0, "Where the loudness of the notes comes from."),
    { .id = "loudness", .name = "Loudness", .min = 1, .max = 100, .defaultValue = 80, .unit = Unit::percent, .description = "The fixed velocity, or how loud the quiet end of a rise or fall is." },
    { .id = "seed", .name = "Seed", .min = 1, .max = 100, .defaultValue = 1, .description = "Another number gives other random notes.", .automatable = false },
    common::toggle ("bypass", "Bypass", false, "Passes the notes on as they are."),
};

static_assert (std::size (table) == ArpDevice::numParameters);

constexpr DataInfo texts[] { { "pattern", "Pattern", DataInfo::Kind::pattern,
    "Up to 32 steps: x next note, c chord, 1-16 one key from the lowest, _ hold, - rest; then ^ v octave, !80 velocity %, *3 repeats, ?50 chance %.", "x x - 1^ _ x!60 c*3 x?50" } };

constexpr double longAgo = -1.0e12;
constexpr int never = std::numeric_limits<int>::max();
int whole (float value)     { return (int) std::lround (value); }
}

ArpDevice::ArpDevice()
{
    for (std::size_t i = 0; i < numParameters; ++i) values[i] = table[i].defaultValue;
    setData (0, arp::parsePattern ({}).data);
}

std::span<const ParameterInfo> ArpDevice::parameters() const    { return table; }
std::span<const DataInfo> ArpDevice::data() const               { return texts; }

std::span<const MeterInfo> ArpDevice::meters() const
{
    static constexpr MeterInfo list[] { { "step", "Step" } };
    return list;
}

void ArpDevice::setData (std::size_t, std::shared_ptr<const PreparedData> data)
{
    pattern.publish (std::static_pointer_cast<const arp::Pattern> (std::move (data)));
}

void ArpDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    if (index == hold && value < 0.5f) keys.dropReleased();
}

void ArpDevice::reset()
{
    keys.clear();
    numVoices = 0;
    nextId = -1;
    ownBeat = expectedBeat = lastStepBeat = notBefore = 0;
    count = chordStep = 0;
    lastPlace = -1;
    wasSong = wasLastStepHeard = false;
    isLost = true;
    shownStep.store (0, std::memory_order_relaxed);
}

//==============================================================================
int ArpDevice::Clock::sampleAfter (double beat) const
{
    // The small part keeps blocks of other sizes, whose first beat is rounded differently, to the same sample.
    const double sample = std::floor ((beat - start) / perSample + 1.0e-4) + 1.0;
    return sample > 1.0e9 ? never : (int) std::max (sample, -1.0e9);
}

double ArpDevice::stepBeats (double beatsPerMinute) const
{
    return values[isFree] > 0.5f ? beatsPerMinute / 60.0 / values[hertz] : noteLengthBeats (whole (values[rate]));
}

double ArpDevice::swungBeat (std::int64_t step, double length) const
{
    return ((double) step + (step % 2 != 0 ? values[swing] * 0.005 : 0.0)) * length;
}

ArpDevice::Clock ArpDevice::clockFor (const Transport& transport, NoteOutput& output)
{
    const double tempo = 60.0 * sampleRate / samplesPerBeat (transport.beatsPerMinute, sampleRate);
    const bool isSong = transport.isPlaying && values[isFree] < 0.5f;
    const Clock clock { isSong ? transport.beatPosition : ownBeat, tempo / (60.0 * sampleRate), isSong };

    // A change of tempo within the last block leaves a small difference, which the next steps make up for.
    if (isSong != wasSong || std::abs (clock.start - expectedBeat) > 0.5)
    {
        endVoices (0, output);
        isLost = true;
        wasSong = isSong;
    }

    return clock;
}

/** Counts the steps before the start of the block as played. */
void ArpDevice::skipToNow (const Clock& clock, double stepLength)
{
    auto step = (std::int64_t) std::ceil (clock.start / stepLength - 1.0e-6) - 1;
    if (swungBeat (step, stepLength) > clock.start) --step;
    const double before = (double) step * stepLength;
    lastStepBeat = isLost ? before : std::max (lastStepBeat, before);
    currentLength = stepLength;
    if (! isLost) return;
    notBefore = longAgo;
    wasLastStepHeard = true;
    isLost = false;
}

void ArpDevice::processNotes (Block& block, NoteOutput& output)
{
    pattern.update();
    const double stepLength = stepBeats (std::clamp (block.transport.beatsPerMinute, 10.0, 999.0));
    auto clock = clockFor (block.transport, output);

    // With another rate the next step is one that is still to come, not one that the old rate would have missed.
    if (isLost || stepLength != currentLength) skipToNow (clock, stepLength);

    for (std::size_t nextEvent = 0;;)
    {
        // Whatever comes first. On the same sample keys go before notes that end, and those before notes that start.
        const int event = nextEvent < block.events.size() ? block.events[nextEvent].sampleOffset : never;
        const auto step = (std::int64_t) std::floor (lastStepBeat / stepLength + 1.0e-6) + 1;
        const int stepAt = std::max (0, clock.sampleAfter (std::max (notBefore, swungBeat (step, stepLength))));
        int voiceAt = never;
        Voice* voice = nullptr;

        for (auto& v : std::span (voices).first (numVoices))
        {
            const int at = std::max (0, clock.sampleAfter (v.id != 0 ? v.end : v.start));
            if (at < voiceAt || (voice != nullptr && at == voiceAt && v.id != 0 && voice->id == 0)) { voiceAt = at; voice = &v; }
        }

        if (event != never && event <= voiceAt && event <= stepAt)
        {
            handle (block.events[nextEvent++], clock, stepLength, output);
        }
        else if (std::min (voiceAt, stepAt) >= block.numSamples)
        {
            break;
        }
        else if (voiceAt <= stepAt)
        {
            if (voice->id == 0) { startVoice (*voice, voiceAt, output); continue; }
            output.add ({ NoteEvent::Type::off, voiceAt, voice->id });
            *voice = voices[--numVoices];
        }
        else
        {
            lastStepBeat = (double) step * stepLength;
            wasLastStepHeard = ! keys.isEmpty();
            if (wasLastStepHeard) play (step, swungBeat (step, stepLength), stepLength);
        }
    }

    if (keys.isEmpty() && numVoices == 0) shownStep.store (0, std::memory_order_relaxed);
    expectedBeat = clock.beatAt (block.numSamples);
    if (! clock.isSong) ownBeat = expectedBeat;
}

//==============================================================================
void ArpDevice::handle (const NoteEvent& e, Clock& clock, double stepLength, NoteOutput& output)
{
    switch (e.type)
    {
        case NoteEvent::Type::on:
            press (e, clock, stepLength, output);
            break;

        case NoteEvent::Type::off:
            keys.release (e.noteId, values[hold] > 0.5f);
            break;

        case NoteEvent::Type::slide:
            keys.slide (e);
            break;

        case NoteEvent::Type::allOff:
            endVoices (e.sampleOffset, output);
            keys.clear();
            count = 0;
            lastPlace = -1;
            output.add (e);
            break;

        default:
            if (e.noteId == 0) output.add (e);
            break;
    }
}

void ArpDevice::press (const NoteEvent& e, Clock& clock, double stepLength, NoteOutput& output)
{
    const bool startsChord = keys.press (e);
    if (! startsChord) return;

    if (whole (values[restart]) == onNewChord)
    {
        count = 0;
        lastPlace = -1;
    }

    if (! clock.isSong)
    {
        // The first note comes with the key.
        endVoices (e.sampleOffset, output);
        clock.start = -e.sampleOffset * clock.perSample;
        lastStepBeat = -stepLength;
        notBefore = longAgo;
        chordStep = 0;
        return;
    }

    // Someone who plays a little late, or with swing, still gets the step they meant.
    const auto step = (std::int64_t) std::llround (lastStepBeat / stepLength);
    const double beat = swungBeat (step, stepLength), now = clock.beatAt (e.sampleOffset);
    chordStep = step + 1;

    if (! wasLastStepHeard && now - beat < 0.5 * stepLength)
    {
        chordStep = step;
        notBefore = now;                    // the other keys of the chord come first
        lastStepBeat = (double) (step - 1) * stepLength;
    }
}

float ArpDevice::loudnessOf (const NoteEvent& key, double place) const
{
    const float low = values[loudness] * 0.01f;

    switch (whole (values[velocity]))
    {
        case 1:  return low;
        case 2:  return key.velocity * (low + (1.0f - low) * (float) place);
        case 3:  return key.velocity * (1.0f - (1.0f - low) * (float) place);
        default: return key.velocity;
    }
}

void ArpDevice::play (std::int64_t step, double beat, double stepLength)
{
    const auto& p = *pattern.latest();
    const bool followsSong = wasSong && whole (values[restart]) == withSong;
    const auto number = followsSong ? std::max<std::int64_t> (0, step) : count;
    const auto roll = wasSong ? step : number;
    const auto place = (std::size_t) (number % p.size);
    const auto& what = p.steps[place];
    ++count;
    shownStep.store ((float) place + 1.0f, std::memory_order_relaxed);

    const auto chanceSeed = (std::uint64_t) whole (values[seed]);
    if (what.kind == arp::Step::Kind::rest || what.kind == arp::Step::Kind::tie) return;
    if (what.chance < 1.0f && Random::hash (chanceSeed + 1000, (std::uint64_t) roll) * 0.5f + 0.5f >= what.chance) return;

    const int numOctaves = whole (values[octaves]), numKeys = keys.size(), total = numKeys * numOctaves;
    const auto turn = number / p.size * p.numNext + p.nextBefore[place];
    const double length = (p.tiesAfter ((int) place) + values[gate] * 0.01) * stepLength;
    const float shift = (float) (12 * what.octave);

    if (what.kind == arp::Step::Kind::chord)
    {
        const double height = numOctaves > 1 ? (double) (number % numOctaves) / (numOctaves - 1) : 1.0;
        for (int i = 0; i < numKeys; ++i)
            add (keys.sorted (i), what, keys.sorted (i).pitch + shift + (float) (12 * (number % numOctaves)), loudnessOf (keys.sorted (i), height), beat, stepLength, length);
    }
    else if (what.kind == arp::Step::Kind::key)
    {
        const auto& key = keys.sorted (what.key % numKeys);
        add (key, what, key.pitch + shift + (float) (12 * (what.key / numKeys)), loudnessOf (key, numKeys > 1 ? (double) (what.key % numKeys) / (numKeys - 1) : 1.0), beat, stepLength, length);
    }
    else
    {
        const auto way = (arp::Order) whole (values[order]);
        lastPlace = arp::placeAt (way, turn, total, chanceSeed + (way == arp::Order::shuffle && ! followsSong ? (std::uint64_t) chordStep * 7919 : 0), roll, lastPlace);
        const auto& key = way == arp::Order::played ? keys.played (lastPlace % numKeys) : keys.sorted (lastPlace % numKeys);
        const double along = total > 1 ? (double) (turn % total) / (total - 1) : 1.0;
        add (key, what, key.pitch + shift + (float) (12 * (lastPlace / numKeys)), loudnessOf (key, along), beat, stepLength, length);
    }
}

/** The notes start when their beat comes, which for the first of them is at once. */
void ArpDevice::add (const NoteEvent& key, const arp::Step& what, float pitch, float loudness, double beat, double stepLength, double length)
{
    if (pitch < 0 || pitch > 127) return;
    const double part = stepLength / what.times;

    for (int i = 0; i < what.times && numVoices < voices.size(); ++i)
    {
        auto note = key;
        note.pitch = pitch;
        note.velocity = std::clamp (loudness * what.velocity, 1.0f / 127.0f, 1.0f);
        const double start = beat + i * part, share = what.times > 1 ? std::min (1.0, length / stepLength) * part : length;
        const double heard = std::max (start, notBefore);
        voices[numVoices++] = { 0, note, heard, std::max (start + share, heard + 0.1 * share) };
    }
}

void ArpDevice::startVoice (Voice& voice, int sample, NoteOutput& output)
{
    voice.note.sampleOffset = sample;
    voice.note.noteId = voice.id = nextId;
    nextId = nextId > -2000000000 ? nextId - 1 : -1;
    const auto id = voice.id;
    const float pitch = voice.note.pitch;
    const auto note = voice.note;

    // An instrument plays a note afresh only after the one before at that pitch has ended.
    for (std::size_t i = 0; i < numVoices;)
    {
        auto& v = voices[i];
        if (v.id == 0 || v.id == id || v.note.pitch != pitch) { ++i; continue; }
        output.add ({ NoteEvent::Type::off, sample, v.id });
        v = voices[--numVoices];
    }

    output.add (note);
}

void ArpDevice::endVoices (int sample, NoteOutput& output)
{
    for (auto& v : std::span (voices).first (numVoices))
        if (v.id != 0) output.add ({ NoteEvent::Type::off, sample, v.id });
    numVoices = 0;
}
}
