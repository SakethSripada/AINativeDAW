#pragma once

#include "dsp/control/Envelope.h"
#include "dsp/control/Glide.h"
#include "dsp/core/Random.h"
#include "dsp/nonlinear/Drive.h"
#include "dsp/synth/VoiceFilter.h"
#include "dsp/synth/VoicePool.h"
#include <array>
#include <cstdint>
#include <utility>

namespace daw::dsp
{
/** One 808 note: a sine or triangle with a pitch drop, extra harmonics and a click, through
    drive, a low-pass and a filter that removes rumble. Mono, as low end should be. */
class BassVoice
{
public:
    /** The filters ring on for this long after the envelope has ended. */
    static constexpr double endFadeSeconds = 0.1;

    /** Values that glide to their new setting while a note sounds. */
    enum Smoothed : std::size_t
    {
        tuning,             // semitones
        punch, drop,        // semitones at the start of the note
        triangle,           // 0 to 1, from sine to triangle
        harmonics,          // 0 to 1
        drive,              // see Drive::process
        tone,               // semitones, as MIDI notes
        keepLevel,          // 0 to 1
        gain,
        numSmoothed
    };

    struct Controls
    {
        std::array<float, numSmoothed> values {};
        double sampleRate = 48000;
        double punchSeconds = 0.02, dropSeconds = 0.2;
        double clickLevel = 0, clickHz = 3000, clickSeconds = 0.004;
        Drive::Curve curve = Drive::Curve::soft;
        EnvelopeSettings amplitude;
    };

    /** Phase is in turns. */
    void start (std::int32_t noteId, double pitch, float bend, float velocityGain, double phase, const Controls&);

    /** Starts the envelopes of a sounding note again while its wave carries on. */
    void restart (std::int32_t noteId, double pitch, float velocityGain, const Controls&);

    void glideTo (double pitch, double seconds, double sampleRate, float curve);
    /** Bends this note alone, smoothly, on top of its pitch. */
    void bendTo (float semitones)       { bendTarget = semitones; }
    void release (const Controls& c)    { amplitude.release (c.amplitude); }
    void fadeOut (int samples)          { fade.start (samples); }
    void kill()                         { active = false; fade.reset(); amplitude.reset(); }

    /** Adds to the output. */
    void render (float* left, float* right, int numSamples, const Controls&);

    bool isActive() const               { return active; }
    bool isFading() const               { return fade.isActive(); }
    bool isReleased() const             { return amplitude.stage() == Envelope::Stage::release; }
    float level() const                 { return (float) amplitude.level(); }
    std::int32_t noteId() const         { return id; }
    void setNoteId (std::int32_t newId) { id = newId; }

private:
    static constexpr int firstHarmonic = 2, numHarmonics = 5;
    using HarmonicLevels = std::array<double, numHarmonics>;

    /** What a control step ramps towards. */
    struct Targets
    {
        double increment = 0;                           // turns per sample
        double gain = 0, triangle = 0, drive = 0;
        HarmonicLevels harmonics {};
    };

    Targets computeTargets (const Controls&) const;
    void beginStep (const Controls&);
    void startEnvelopes (const Controls&);
    double nextBody();
    double nextClick();

    std::int32_t id = 0;
    double phase = 0;
    float velocityGain = 1;
    double punchLevel = 0, dropLevel = 0;               // 1 at the start of the note, then decaying
    double clickLevel = 0, clickDecay = 0;
    Random random;

    Glide glide;
    Envelope amplitude;
    FadeOut fade;
    Svf clickFilter, rumbleFilter;
    Svf::Coefficients clickShape, rumbleShape;
    Drive distortion;
    VoiceFilter toneFilter;

    std::array<float, numSmoothed> smoothed {};
    float bend = 0, bendTarget = 0;                     // semitones
    Targets now, target, step;
    int stepLeft = 0;
    bool active = false;
};
}
