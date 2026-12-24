#include "BassVoice.h"
#include "dsp/core/Sine.h"

namespace daw::dsp
{
namespace
{
constexpr int longestStep = 16;

/** A triangle in phase with a sine. Its two corners are rounded over one sample either side,
    which removes most of the aliasing a sharp corner has. */
double triangleOfTurns (double phase, double increment)
{
    double y = phase < 0.25 ? 4.0 * phase : phase < 0.75 ? 2.0 - 4.0 * phase : 4.0 * phase - 4.0;

    const auto corner = [&] (double at)
    {
        const double distance = std::abs (phase - at) / increment;
        return distance < 1.0 ? (1.0 - distance) * (1.0 - distance) * (1.0 - distance) / 6.0 : 0.0;
    };

    return y + 8.0 * increment * (corner (0.75) - corner (0.25));
}
}

void BassVoice::start (std::int32_t noteId, double pitch, float startBend, float newGain, double startPhase, const Controls& controls)
{
    phase = startPhase;
    smoothed = controls.values;
    bend = bendTarget = startBend;
    amplitude.reset();
    fade.reset();
    distortion.reset();
    clickFilter.reset();
    rumbleFilter.reset();
    rumbleShape = Svf::Coefficients::highPass (20.0, std::sqrt (0.5), controls.sampleRate);
    toneFilter.start (VoiceFilter::Type::lowPass24);
    random = Random (1);                                // the same click every time, so renders repeat
    active = true;

    id = noteId;
    velocityGain = newGain;
    glide.jumpTo (pitch);
    startEnvelopes (controls);
    now = computeTargets (controls);
}

void BassVoice::restart (std::int32_t noteId, double pitch, float newGain, const Controls& controls)
{
    id = noteId;
    velocityGain = newGain;
    glide.jumpTo (pitch);
    startEnvelopes (controls);
}

void BassVoice::startEnvelopes (const Controls& controls)
{
    amplitude.start (controls.amplitude);
    punchLevel = dropLevel = 1;
    clickLevel = controls.clickLevel;
    clickDecay = std::exp (-3.0 / (controls.clickSeconds * controls.sampleRate));       // down 26 dB in the time set
    clickShape = Svf::Coefficients::bandPass (controls.clickHz, 0.8, controls.sampleRate);
    stepLeft = 0;
}

void BassVoice::glideTo (double pitch, double seconds, double sampleRate, float curve)
{
    glide.glideTo (pitch, std::llround (seconds * sampleRate), curve);
    stepLeft = 0;
}

BassVoice::Targets BassVoice::computeTargets (const Controls& controls) const
{
    Targets t;
    const double pitch = glide.value() + smoothed[tuning] + bend;
    const double hz = pitchToHz (pitch + smoothed[punch] * punchLevel + smoothed[drop] * dropLevel);
    t.increment = std::min (hz, 0.25 * controls.sampleRate) / controls.sampleRate;
    t.triangle = smoothed[triangle];
    t.drive = smoothed[drive];

    // Only harmonics that a phone can play are worth the headroom, so they fade in between 70
    // and 140 Hz. Which ones they are therefore depends on the note.
    double sum = 0;

    for (int i = 0; i < numHarmonics; ++i)
    {
        const double audible = std::clamp ((hz * (firstHarmonic + i) - 70.0) / 70.0, 0.0, 1.0);
        t.harmonics[(std::size_t) i] = audible * smoothed[harmonics] / (1.0 + i);
        sum += t.harmonics[(std::size_t) i];
    }

    // Leave the peak level of the body about where it was.
    for (auto& h : t.harmonics)
        h *= sum > 0.0 ? std::min (1.0, 0.6 * smoothed[harmonics] / sum) : 0.0;

    // Hearing loses about 6 dB per octave at these pitches.
    const double octavesBelowA1 = std::clamp ((33.0 - pitch) / 12.0, -2.0, 1.5);
    t.gain = smoothed[gain] * velocityGain * std::exp2 (octavesBelowA1 * smoothed[keepLevel]);
    return t;
}

void BassVoice::beginStep (const Controls& controls)
{
    stepLeft = glide.samplesLeft() > 0 ? (int) std::min<std::int64_t> (longestStep, glide.samplesLeft()) : longestStep;
    glide.advance (stepLeft);

    const double seconds = stepLeft / controls.sampleRate;
    punchLevel *= std::exp (-seconds / controls.punchSeconds);
    dropLevel *= std::exp (-seconds / controls.dropSeconds);

    // Without this the pitch would keep creeping for as long as the note lasts.
    if (punchLevel < 1.0e-6) punchLevel = 0;
    if (dropLevel < 1.0e-6) dropLevel = 0;

    const float follow = std::min (1.0f, (float) (seconds / 0.01));

    const auto approach = [=] (float& value, float goal)
    {
        const float distance = goal - value;
        value = std::abs (distance) < 1.0e-4f ? goal : value + distance * follow;
    };

    for (std::size_t i = 0; i < smoothed.size(); ++i)
        approach (smoothed[i], controls.values[i]);

    approach (bend, bendTarget);

    target = computeTargets (controls);
    const double scale = 1.0 / stepLeft;
    step.increment = (target.increment - now.increment) * scale;
    step.gain = (target.gain - now.gain) * scale;
    step.triangle = (target.triangle - now.triangle) * scale;
    step.drive = (target.drive - now.drive) * scale;

    for (std::size_t i = 0; i < step.harmonics.size(); ++i)
        step.harmonics[i] = (target.harmonics[i] - now.harmonics[i]) * scale;

    toneFilter.update (VoiceFilter::Type::lowPass24, pitchToHz (smoothed[tone]), 0.0, stepLeft, controls.sampleRate);
}

double BassVoice::nextBody()
{
    const double sine = sineOfTurns (phase);
    double body = sine;

    if (now.triangle > 0.0)
        body += (triangleOfTurns (phase, now.increment) - sine) * now.triangle;

    if (smoothed[harmonics] > 0.0f)
    {
        // sin (n x) = 2 cos (x) sin ((n - 1) x) - sin ((n - 2) x)
        const double twoCos = 2.0 * sineOfTurns (phase + 0.25);
        double previous = sine, current = twoCos * sine;

        for (std::size_t i = 0; i < now.harmonics.size(); ++i)
        {
            body += now.harmonics[i] * current;
            now.harmonics[i] += step.harmonics[i];
            previous = std::exchange (current, twoCos * current - previous);
        }
    }

    phase += now.increment;
    phase -= std::floor (phase);
    return body;
}

double BassVoice::nextClick()
{
    if (clickLevel == 0.0)
        return 0;

    const double click = clickFilter.process (clickLevel * random.bipolar(), clickShape);
    clickLevel *= clickDecay;

    if (clickLevel < 1.0e-6)
        clickLevel = 0;

    return click;
}

void BassVoice::render (float* left, float* right, int numSamples, const Controls& controls)
{
    for (int i = 0; i < numSamples; ++i)
    {
        if (stepLeft == 0)
            beginStep (controls);

        const double body = nextBody() * amplitude.next (controls.amplitude);
        const double driven = distortion.process (body + nextClick(), now.drive, controls.curve);
        const double filtered = toneFilter.processMono (rumbleFilter.process (driven, rumbleShape));
        const float out = (float) (filtered * now.gain) * fade.next();
        left[i] += out;
        right[i] += out;

        now.increment += step.increment;
        now.gain += step.gain;
        now.triangle += step.triangle;
        now.drive += step.drive;

        if (--stepLeft == 0)
            now = target;

        // The filters ring on after the envelope ends, so let them finish.
        if (amplitude.hasEnded (controls.amplitude))
            fade.start ((int) (endFadeSeconds * controls.sampleRate));

        if (fade.isFinished())
        {
            kill();
            return;
        }
    }
}
}
