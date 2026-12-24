#pragma once

#include "VoiceFilter.h"
#include "VoicePool.h"
#include "dsp/control/Envelope.h"
#include "dsp/control/Glide.h"
#include "dsp/control/Lfo.h"
#include "dsp/sample/SampleReader.h"
#include <optional>

namespace daw::dsp
{
/** Plays one note of a sample. Shared by the sampler and the slicer.

    Pitch, filter and gain are worked out in steps of up to 16 samples that start with the
    note rather than with the block, and are ramped in between. The result is therefore the
    same for any block size, and a glide ends on the exact sample it should. */
class SampleVoice
{
public:
    /** Values that glide to their new setting while a note sounds. */
    enum Smoothed : std::size_t
    {
        tuning,             // semitones
        gain, pan,          // pan is -1 to 1
        cutoff,             // semitones, as MIDI notes
        resonance,          // 0 to 1
        keyTracking,        // semitones of cutoff per semitone of pitch
        filterEnvelope,     // semitones
        pitchEnvelope,      // semitones
        lfoPitch,           // semitones; one per LFO from here on
        lfoCutoff = lfoPitch + 2,
        lfoVolume = lfoCutoff + 2,                      // 0 to 1
        lfoPan = lfoVolume + 2,
        numSmoothed = lfoPan + 2
    };

    /** Everything a device sets for all of its voices. */
    struct Controls
    {
        std::array<float, numSmoothed> values {};
        double sampleRate = 48000;
        double speed = 1;                               // playback speed on top of pitch
        VoiceFilter::Type filter = VoiceFilter::Type::off;
        std::array<LfoSettings, 2> lfos;
        EnvelopeSettings amplitude, filterShape, pitchShape;
    };

    struct Note
    {
        const SampleBuffer* buffer = nullptr;           // the caller keeps it alive while isActive()
        SampleRegion region;
        std::int32_t id = 0;
        double root = 60;                               // the pitch that plays at original speed
        double pitch = 60;
        double tuning = 0;                              // semitones on top of the controls
        float bend = 0;                                 // semitones; see bendTo()
        float gain = 1, pan = 0;                        // on top of the controls
        float fadeInSeconds = 0;
        float fadeOutSeconds = 0;                       // before the end of the region
    };

    void start (const Note&, const Controls&);

    /** Moves to a new pitch over an exact time, from wherever the pitch is, without restarting. */
    void glideTo (double pitch, double seconds, double sampleRate, float curve);

    /** Bends this note alone, smoothly, on top of its pitch. */
    void bendTo (float semitones)       { note.bend = semitones; }

    /** Lets the note go. Either the release stage starts, or a loop ends and the rest plays out. */
    void release (bool leaveLoop, const Controls&);
    void fadeOut (int samples)          { fade.start (samples); }
    void kill();

    /** Changes the end or the loop while the note sounds, with a short crossfade. */
    void setRegion (SampleRegion, double sampleRate);

    /** Adds to the output. */
    void render (float* left, float* right, int numSamples, const Controls&);

    bool isActive() const               { return active; }
    bool isFading() const               { return fade.isActive(); }
    bool isReleased() const             { return amplitude.stage() == Envelope::Stage::release; }
    float level() const;

    std::int32_t noteId() const         { return note.id; }
    void setNoteId (std::int32_t id)    { note.id = id; }
    double pitch() const                { return glide.value(); }
    const SampleRegion& region() const  { return head.region; }

    /** In the audio as stored, for showing where the note is. */
    double sourceFrame() const          { return head.region.toSource (head.position); }

private:
    struct Head
    {
        SampleRegion region;
        double position = 0;
        bool hasLooped = false;

        /** False once the region has been played. */
        bool advance (double frames);
    };

    /** What a control step ramps towards. */
    struct Targets
    {
        double increment = 0;                           // frames per sample
        float left = 0, right = 0;                      // gains
        double cutoffHz = 0;
    };

    Targets computeTargets (const Controls&) const;
    void beginStep (const Controls&);
    float edgeGain (double framesPerSample) const;

    static constexpr int longestStep = 16;

    Note note;
    std::optional<SampleReader> reader;
    SampleReader::Speed readSpeed;
    Head head, previousHead;
    int headFadeLeft = 0, headFadeLength = 1;

    Glide glide;
    Envelope amplitude, filterShape, pitchShape;
    std::array<Lfo, 2> lfos;
    VoiceFilter filter;
    FadeOut fade;

    std::array<float, numSmoothed> smoothed {};
    float bend = 0;                                     // follows the note's
    Targets now, target;
    double incrementStep = 0;
    float leftStep = 0, rightStep = 0;
    int stepLeft = 0;
    double fadeInSamples = 0, fadeOutSamples = 0;
    std::int64_t samplesPlayed = 0;
    bool active = false, hasLeftLoop = false;
};
}
