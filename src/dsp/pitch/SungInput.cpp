#include "SungInput.h"

namespace daw::dsp
{
VoiceRange SungInput::hertzOf (Range range)
{
    switch (range)
    {
        case Range::low:    return { 60, 520 };
        case Range::middle: return { 110, 800 };
        case Range::high:   return { 165, 1200 };
        case Range::any:    break;
    }

    return { 70, 1100 };
}

void SungInput::prepare (double rate, Range range)
{
    sampleRate = rate;
    tracker.prepare (rate, hertzOf (range));

    // Grains reach back a few periods behind the sound that is played now.
    recording.prepare ((int) (2.0 * tracker.longestDelay() + 6.0 * tracker.longestPeriod()), tracker.hop());
    reset();
}

void SungInput::reset()
{
    tracker.reset();
    recording.reset();
    readings.clear();
    periods.reset();
    corrector.rest();
    sinceReading = 0;
    sung = chosen = -1;
}

void SungInput::write (const float* left, const float* right, int numSamples)
{
    recording.write (left, right, numSamples);

    // Uneven shares never cancel out, not even when one side is the other turned over.
    for (int n = 0; n < numSamples; ++n)
        tracker.push (0.65f * left[n] + 0.35f * right[n]);

    sinceReading += numSamples;
}

bool SungInput::update (const PitchCorrector::Settings& settings, const HeldNotes& held)
{
    if (sinceReading < tracker.hop()) return false;

    sinceReading = 0;
    const auto& reading = tracker.reading();
    double shift = 0, pitch = -1;

    if (reading.isVoiced)
    {
        pitch = 69.0 + 12.0 * std::log2 (sampleRate / (reading.period * 440.0));
        shift = corrector.follow (pitch, tracker.hop() / sampleRate, settings, held);
    }
    else
    {
        corrector.rest();
    }

    readings.add (reading, shift, corrector.note().value_or (0.0));
    periods.update (tracker, readings);
    sung.store ((float) pitch, std::memory_order_relaxed);
    chosen.store ((float) corrector.note().value_or (-1.0), std::memory_order_relaxed);
    return true;
}
}
