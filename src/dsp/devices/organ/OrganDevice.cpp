#include "dsp/devices/organ/OrganDevice.h"
#include "dsp/core/Denormals.h"
#include "dsp/core/Simd.h"
#include <bit>

namespace daw::dsp
{
using namespace organ;

namespace
{
constexpr double longestScan = 0.0012;                  // seconds of delay at the far end of the line
}

OrganDevice::OrganDevice()
{
    for (std::size_t i = 0; i < parameterTable.size(); ++i) settings.set (i, parameterTable[i].defaultValue);
}

void OrganDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    voices.prepare (sampleRate);
    context.voiceRate = voices.voiceRate();
    amplifier.prepare (context.voiceRate);
    line.assign (std::bit_ceil ((std::size_t) (longestScan * context.voiceRate) + 8), 0.0f);

    for (int w = 0; w < numWheels; ++w)
    {
        context.hz[(std::size_t) w] = hzOfWheel (w);
        leaks[(std::size_t) w] = 0.5f + 0.5f * Random::hash (91, (std::uint64_t) w);
    }

    reset();
}

void OrganDevice::reset()
{
    voices.reset();
    settings.snap();
    amplifier.reset();
    std::fill (line.begin(), line.end(), 0.0f);
    linePosition = 0;
    scannerPhase = 0;
    keysDown = 0;
    isFirstTick = true;

    // Wheels stand anywhere when the motor starts.
    for (std::size_t w = 0; w < context.phase.size(); ++w) context.phase[w] = 0.5 + 0.5 * (double) Random::hash (7, w);
}

void OrganDevice::tick()
{
    settings.follow ((float) onePoleCoefficient (0.006, sampleRate / struck::samplesPerTick));
    const double samples = struck::samplesPerTick * context.voiceRate / sampleRate;

    for (std::size_t i = 0; i < context.drawbars.size(); ++i)
    {
        // The last step to 0 goes all the way to silence.
        const float out = settings[drawbars + i], goal = 0.22f * std::exp2 (0.5f * (out - 8.0f)) * std::min (1.0f, out);
        context.drawbars[i] = isFirstTick ? goal : context.drawbars[i];
        context.drawbarSteps[i] = (goal - context.drawbars[i]) / (float) samples;
    }

    context.percussion = (Percussion) settings.whole (percussion);
    context.percussionLevel = 0.55f * settings.share (percussionLevel) * settings.share (percussionLevel);
    context.percussionFall = (float) std::exp (-6.9078 / ((double) settings[percussionDecay] * 0.001 * context.voiceRate));
    context.click = settings.share (click);
    context.dynamics = settings.share (velocity);
    context.shift = settings[transpose] + settings.share (tune);
    context.impurity = 0.05f * settings.share (leakage);
    context.isFolded = settings.whole (foldback) == 1;

    double held = 0;
    voices.forEachActive ([&] (OrganVoice& v) { if (! v.isReleased()) held = 1; });
    keysDown += (held - keysDown) * 0.15;
    if (keysDown < 1.0e-4) keysDown = 0;
    leakShare.aim (0.004 * keysDown * (double) (settings.share (leakage) * settings.share (leakage)), samples, isFirstTick);

    constexpr double depths[] { 0, 0.33, 0.62, 1, 0.33, 0.62, 1 };
    const auto kind = (std::size_t) settings.whole (vibrato);
    const auto toward = [&] (struck::Slope& s, double goal) { s.aim (isFirstTick ? goal : s.value + (goal - s.value) * 0.06, samples, isFirstTick); };
    toward (depth, depths[kind]);
    toward (moving, kind == 0 ? 0.0 : kind <= 3 ? 1.0 : 0.7);
    toward (still, kind == 0 ? 1.0 : kind <= 3 ? 0.0 : 0.7);

    amplifier.aim (settings[drive], settings[bass], settings[treble], samples, isFirstTick);
    const double out = settings[level] <= parameterTable[level].min ? 0.0 : (double) dbToGain (settings[level]);
    for (auto& g : amplifier.gains) g.aim (out, samples, isFirstTick);
    isFirstTick = false;
}

void OrganDevice::addLeakage (struck::Piece& piece, int samples)
{
    if (leakShare.value == 0.0 && leakShare.step == 0.0) return;
    alignas (32) std::array<float, numLeaks> phase {}, step {};

    for (std::size_t w = 0; w < context.phase.size(); ++w)
    {
        phase[w] = (float) context.phase[w];
        step[w] = (float) (context.hz[w] / context.voiceRate);
    }

    for (int n = 0; n < samples; ++n)
    {
        Float8 sum (0.0f);
        for (std::size_t w = 0; w < numLeaks; w += 8)
            sum = mulAdd (sinCycles (mulAdd (Float8::load (step.data() + w), Float8 ((float) n), Float8::load (phase.data() + w))), Float8::load (leaks.data() + w), sum);

        alignas (32) float parts[8];
        sum.store (parts);
        float total = 0;
        for (float p : parts) total += p;
        total *= (float) (leakShare.value + leakShare.step * n);
        piece.left[(std::size_t) n] += total;
        piece.right[(std::size_t) n] += total;
    }
}

/** The organ is one sound until its amplifier, so one side is enough. */
void OrganDevice::scan (struck::Piece& piece, int samples)
{
    const auto mask = line.size() - 1;
    const double turn = (double) settings[vibratoRate] / context.voiceRate;

    for (int n = 0; n < samples; ++n)
    {
        line[linePosition] = piece.left[(std::size_t) n];

        // Along the line and back, with the corners rounded as the pickup slows between two taps.
        const double along = 0.5 - 0.5 * std::cos (twoPi * scannerPhase), back = 2.0 + along * (depth.value + depth.step * n) * longestScan * context.voiceRate;
        const auto whole = (std::size_t) back;
        const float t = (float) (back - (double) whole);
        const auto at = [&] (std::size_t delay) { return line[(linePosition - delay) & mask]; };
        const float a = at (whole - 1), b = at (whole), c = at (whole + 1), d = at (whole + 2);
        const float moved = b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));

        const float y = moved * (float) (moving.value + moving.step * n) + at (0) * (float) (still.value + still.step * n);
        piece.left[(std::size_t) n] = piece.right[(std::size_t) n] = y;
        linePosition = (linePosition + 1) & mask;
        scannerPhase += turn;
        scannerPhase -= std::floor (scannerPhase);
    }
}

void OrganDevice::finish (struck::Piece& piece, int samples)
{
    addLeakage (piece, samples);
    scan (piece, samples);
    amplifier.process (piece, samples);

    for (std::size_t w = 0; w < context.phase.size(); ++w)
    {
        context.phase[w] += context.hz[w] * samples / context.voiceRate;
        context.phase[w] -= std::floor (context.phase[w]);
    }

    for (std::size_t i = 0; i < context.drawbars.size(); ++i) context.drawbars[i] += context.drawbarSteps[i] * (float) samples;
    for (auto* s : { &leakShare, &depth, &moving, &still }) s->advance (samples);
}

void OrganDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;
    voices.process (block, context, settings.whole (Parameter::voices), [this] { tick(); }, [this] (struck::Piece& p, int n) { finish (p, n); });
}
}
