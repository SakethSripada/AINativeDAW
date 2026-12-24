#pragma once

#include "dsp/Processor.h"
#include "dsp/control/Glide.h"
#include "dsp/core/Math.h"
#include "dsp/core/Random.h"
#include "dsp/resample/Halfband.h"
#include "dsp/synth/VoicePool.h"
#include <utility>

namespace daw::dsp::struck
{
/** Audio runs in pieces of at most this many samples, which end at the same places whatever the host's
    blocks are. Settings that move are read again at each. */
constexpr int samplesPerTick = 32, maxPiece = 2 * samplesPerTick;

struct Piece
{
    alignas (32) std::array<float, (std::size_t) maxPiece> left, right;
};

struct KeyPress
{
    std::int32_t noteId = 0;
    double pitch = 60;
    float velocity = 0.8f, pan = 0;
    std::uint64_t seed = 1;
    bool isAlone = true;                        // no other key was down
};

/** What the notes of instruments with one string, bar or tine for each key have in common: who is
    sounding, where its pitch is, and how it ends. The sound comes from whoever derives from it. */
class KeyedVoice
{
public:
    virtual ~KeyedVoice() = default;

    bool isActive() const                       { return isPlaying; }
    bool isReleased() const                     { return ! isHeld; }
    bool isFading() const                       { return fade.isActive(); }
    void fadeOut (int samples)                  { fade.start (samples); }
    void kill()                                 { isPlaying = false; fade.reset(); }
    std::int32_t noteId() const                 { return press.noteId; }

    /** The key that was struck, wherever the pitch has gone since. */
    double key() const                          { return press.pitch; }

    /** 0 to 1, as loud as it is beside a hard stroke. */
    virtual float level() const = 0;

protected:
    KeyPress press;
    double pitch = 60;                          // now, with glide and bends
    float pressure = 0;                         // 0 to 1, followed smoothly
    bool isHeld = false;
    FadeOut fade;

    void finish()                               { isPlaying = false; }

private:
    template <typename, int> friend class KeyedVoices;
    static constexpr double vibratoHz = 5.4;
    static constexpr float mostVibrato = 0.35f; // semitones

    Glide glide;
    float bend = 0, heardBend = 0, wantedPressure = 0;
    double sway = 0;                            // where the vibrato is, in turns
    bool isPlaying = false;

    void begin (const KeyPress& p, float startBend)
    {
        press = p;
        glide.jumpTo (p.pitch);
        bend = heardBend = startBend;
        pressure = wantedPressure = 0;
        sway = 0;
        isHeld = isPlaying = true;
        fade.reset();
    }

    /** `vibrato` is what the modulation wheel asks for; pressure on the key does the same for one note. */
    void follow (int samples, float allBend, float allPressure, float vibrato, float share, double sampleRate)
    {
        glide.advance (samples);
        heardBend += (bend - heardBend) * share;
        pressure += (std::max (wantedPressure, allPressure) - pressure) * share;
        sway += vibratoHz * samples / sampleRate;
        sway -= std::floor (sway);
        pitch = glide.value() + (double) (heardBend + allBend + mostVibrato * std::max (pressure, vibrato) * (float) std::sin (twoPi * sway));
    }
};

/** Plays notes on such voices. Voice derives from KeyedVoice and has, with Context what they share:

        bool canGoOn (const Context&) const                 whether a new stroke may go on with what still rings
        void strike (const Context&, bool isRinging)        a new note, also on one that still rings
        void letGo (const Context&, float velocity)
        void tick (const Context&)                          before each piece; pitch and pressure are up to date
        void render (const Context&, Piece&, int samples)   adds to the piece, at the voices' own rate

    Voices run at twice the sample rate where that is low, because what they do bends the sound. */
template <typename Voice, int maxPolyphony>
class KeyedVoices
{
public:
    void prepare (double rate)
    {
        sampleRate = rate;
        oversampling = rate < 80000 ? 2 : 1;
        halfband.prepare (std::min (20000.0, 0.4535 * rate) / (2.0 * rate), 100);
        latency = oversampling == 2 ? (int) std::lround (halfband.downDelay()) : 0;
        reset();
    }

    void reset()
    {
        voices.reset();
        halfband.reset();
        random = Random (1);
        samplesToTick = 0;
        bend = heardBend = wheel = heardWheel = channelPressure = 0;
    }

    double voiceRate() const                    { return sampleRate * oversampling; }
    int voiceSamplesPerTick() const             { return samplesPerTick * oversampling; }
    int latencySamples() const                  { return latency; }

    /** `atTick` runs before each tick and `afterVoices` gets the sum of the voices, both at the voices'
        rate; what is in the piece then goes to the block. */
    template <typename Context, typename AtTick, typename AfterVoices>
    void process (Block& block, const Context& context, int polyphony, AtTick&& atTick, AfterVoices&& afterVoices)
    {
        auto event = block.events.begin();

        for (int position = 0; position < block.numSamples;)
        {
            const bool isTick = samplesToTick == 0;

            if (isTick)
            {
                samplesToTick = samplesPerTick;
                heardBend += (bend - heardBend) * share();
                heardWheel += (wheel - heardWheel) * share();
                atTick();
                voices.forEachActive ([&] (Voice& v) { v.follow (samplesPerTick, heardBend, channelPressure, heardWheel, share(), sampleRate); v.tick (context); });
            }

            for (; event != block.events.end() && event->sampleOffset <= position; ++event)
                handle (*event, context, polyphony);

            int length = std::min (block.numSamples - position, samplesToTick);
            if (event != block.events.end()) length = std::min (length, event->sampleOffset - position);

            const int voiceSamples = length * oversampling;
            std::fill_n (piece.left.data(), voiceSamples, 0.0f);
            std::fill_n (piece.right.data(), voiceSamples, 0.0f);
            voices.forEachActive ([&] (Voice& v) { v.render (context, piece, voiceSamples); });
            afterVoices (piece, voiceSamples);

            if (oversampling == 2)
            {
                float* const audio[] { piece.left.data(), piece.right.data() };
                halfband.down (audio, audio, length);
            }

            for (int i = 0; i < length; ++i)
            {
                block.left[position + i] += piece.left[(std::size_t) i];
                block.right[position + i] += piece.right[(std::size_t) i];
            }

            position += length;
            samplesToTick -= length;
        }

        for (; event != block.events.end(); ++event)
            handle (*event, context, polyphony);
    }

    template <typename Function>
    void forEachActive (Function&& f)           { voices.forEachActive (f); }

private:
    static constexpr double fadeSeconds = 0.004, followSeconds = 0.004;

    float share() const                         { return (float) onePoleCoefficient (followSeconds, sampleRate / samplesPerTick); }

    template <typename Context>
    void handle (const NoteEvent& e, const Context& context, int polyphony)
    {
        const auto withId = [&] (auto&& action) { voices.forEachSounding ([&] (Voice& v) { if (v.noteId() == e.noteId) action (v); }); };

        switch (e.type)
        {
            case NoteEvent::Type::on:
            {
                // A key has one string, so striking it again goes on with what still rings.
                Voice* voice = nullptr;
                bool isAlone = true;
                voices.forEachSounding ([&] (Voice& v)
                {
                    if (v.key() == (double) e.pitch) voice = &v;
                    isAlone = isAlone && ! v.isHeld;
                });
                const int fadeSamples = (int) std::lround (fadeSeconds * voiceRate());
                if (voice != nullptr && ! voice->canGoOn (context)) std::exchange (voice, nullptr)->fadeOut (fadeSamples);
                const bool isRinging = voice != nullptr;
                if (! isRinging) voice = &voices.claim (polyphony, fadeSamples);

                const auto seed = ((std::uint64_t) random.bits() << 32) | random.bits();
                voice->begin ({ e.noteId, (double) e.pitch, e.velocity, e.pan, seed, isAlone }, e.bendSemitones);
                voice->follow (0, heardBend, channelPressure, heardWheel, 1.0f, sampleRate);
                voice->strike (context, isRinging);
                voice->tick (context);
                return;
            }

            case NoteEvent::Type::off:
                return withId ([&] (Voice& v) { if (std::exchange (v.isHeld, false)) v.letGo (context, e.velocity); });

            case NoteEvent::Type::allOff:
                return voices.forEachSounding ([&] (Voice& v) { if (std::exchange (v.isHeld, false)) v.letGo (context, 0); });

            case NoteEvent::Type::slide:
                return withId ([&] (Voice& v) { v.glide.glideTo ((double) e.pitch, std::llround ((double) e.slideSeconds * sampleRate), 0); });

            case NoteEvent::Type::noteBend:         return withId ([&] (Voice& v) { v.bend = e.bendSemitones; });
            case NoteEvent::Type::pressure:         return withId ([&] (Voice& v) { v.wantedPressure = e.value; });
            case NoteEvent::Type::channelPressure:  channelPressure = e.value; return;
            case NoteEvent::Type::pitchBend:        bend = e.bendSemitones; return;
            case NoteEvent::Type::wheel:            wheel = e.value; return;
            case NoteEvent::Type::timbre:           return;
        }
    }

    VoicePool<Voice, maxPolyphony> voices;
    HalfbandIir halfband;
    Piece piece;
    Random random;
    double sampleRate = 48000;
    int oversampling = 2, latency = 0, samplesToTick = 0;
    float bend = 0, heardBend = 0, wheel = 0, heardWheel = 0, channelPressure = 0;
};
}
