#include "WearNoise.h"
#include "dsp/core/FastMath.h"
#include "dsp/devices/tape/Transport.h"

namespace daw::dsp::tape
{
namespace
{
constexpr float hearable = 0.0005f;                     // -66 dB, which counts as sound

/** Decibels at 100 %, going down evenly to 45 dB less just above 0 %, where it is off. */
float levelOf (float percent, float mostDb)     { return percent <= 0 ? 0.0f : dbToGain (mostDb - 45 * (1 - percent * 0.01f)) * std::min (1.0f, percent * 0.5f); }
}

void WearNoise::prepare (double rate)
{
    sampleRate = rate;
    for (auto* s : { &hissLevel, &crackleLevel, &rumbleLevel, &always }) s->prepare (sampleRate, 0.05);
    rise = onePoleCoefficient (0.05, sampleRate);
    fall = onePoleCoefficient (fadeSeconds / 6.9, sampleRate);
    holdSamples = 0.4 * sampleRate;
    const auto edge = [&] (double hz) { return std::tan (pi * std::min (0.45, hz / sampleRate)); };
    dustShape = StereoSection::Coefficients::fromSvf (edge (2300), 1 / 0.9, 0, 1 / 0.9, 0.35);
    motorShape = StereoSection::Coefficients::fromSvf (edge (38), 1 / 2.2, 0, 1 / 2.2, 0.3);
}

void WearNoise::set (const Values& v)
{
    const auto kind = (Medium) (int) v[medium];
    const double tapeSpeed = kind == Medium::record ? 1.5 : (double) v[speed];

    // The noise per hertz is the same at any sample rate, so there is more of it in all at a higher one.
    const float perHertz = (float) std::sqrt (sampleRate / 48000);
    hissLevel.setTarget (levelOf (v[hiss], -36.0f + 1.5f * (float) tapeSpeed) * perHertz);
    crackleAmount = v[crackle] * 0.01f;
    crackleLevel.setTarget (levelOf (v[crackle], -6) * perHertz * perHertz);          // a click is one sample, however short that is
    rumbleLevel.setTarget (levelOf (v[rumble], 14) * perHertz);
    always.setTarget (v[noiseFades] >= 0.5f ? 0.0f : 1.0f);

    // Slow tape and records hiss lower than fast tape does.
    const auto edge = [&] (double hz) { return fastTanPi (std::min (0.45, hz / sampleRate)); };
    highShape = StereoSection::Coefficients::fromSvf (edge (kind == Medium::record ? 500 : 1500), 1.6, 1, 0.8, 0.12);
    lowShape = StereoSection::Coefficients::fromSvf (edge (kind == Medium::record ? 7000 : 15000 / (1 + 0.25 * tapeSpeed)), 1.6, 0, 0, 1);
}

void WearNoise::reset (const Values& v)
{
    set (v);
    for (auto* s : { &hissLevel, &crackleLevel, &rumbleLevel, &always }) s->snap (s->targetValue());
    random = Random (5);
    turn = 0;
    for (auto& s : scratches) s = random.unipolar();
    for (auto& l : scratchLevels) l = 0.4 + 0.6 * random.unipolar();
    for (auto* f : { &hissHigh, &hissLow, &dust, &motor }) f->reset();
    presence = 0;
    held = 0;
}

/** Most dust is small. Now and then there is a bigger piece, and scratches come by once in each turn. */
double WearNoise::nextClick()
{
    const double before = turn;
    turn += Transport::turnHz / sampleRate;
    double click = 0;

    if (const double chance = random.unipolar(); chance < (2 + 38 * crackleAmount) / sampleRate)
    {
        const double size = random.unipolar();
        click = (0.08 + 0.92 * size * size * size * size * size) * (random.unipolar() < 0.5f ? -1 : 1);
    }

    for (std::size_t i = 0; i < scratches.size(); ++i)
        if (before < scratches[i] && turn >= scratches[i] && crackleAmount * 4 > (float) i) click += scratchLevels[i] * (0.7 + 0.3 * random.unipolar());

    if (turn >= 1) turn -= 1;
    return click;
}

void WearNoise::add (const float* const* sound, float* left, float* right, int numSamples)
{
    // This runs on while nothing of it is heard, so that it doesn't matter when it was turned up.
    for (int n = 0; n < numSamples; ++n)
    {
        if (std::max (std::abs (sound[0][n]), std::abs (sound[1][n])) > hearable) held = (int) holdSamples;
        const double open = std::max (held > 0 ? 1.0 : 0.0, (double) always.next());
        if (held > 0) --held;
        presence += (open - presence) * (open > presence ? rise : fall);

        const double whiteRight = random.bipolar(), whiteLeft = random.bipolar();
        const Double2 white (whiteLeft, whiteRight);
        const auto hissing = hissLow.process (hissHigh.process (white, highShape), lowShape) * (double) hissLevel.next();
        const auto turning = motor.process (Double2 (random.bipolar()) * 0.9 + white * 0.25, motorShape) * (0.02 * rumbleLevel.next());

        // A piece of dust sits on one wall of the groove more than on the other.
        const double click = nextClick(), side = click != 0 ? 0.6 * random.bipolar() : 0;
        const auto dusty = dust.process (Double2 (click * (1 - side), click * (1 + side)), dustShape) * (double) crackleLevel.next();
        const auto sum = (hissing + turning + dusty) * presence;
        left[n] += (float) sum.first();
        right[n] += (float) sum.second();
    }
}
}
