#include "BandVocoder.h"
#include "dsp/core/FastMath.h"
#include "dsp/core/Math.h"

namespace daw::dsp
{
namespace
{
/** Bands of the played sound that are softer than this aren't lifted any further, or hum would be. */
constexpr float softest = 0.001f;

/** Brings a vocoded voice to about the level it came in with. */
constexpr float makeup = 1.2f;

/** The usual level of a band of the built-in synth, which stays as it is when nothing is evened out. */
constexpr float usual = 0.02f;
}

void BandVocoder::prepare (double rate)
{
    sampleRate = rate;
    for (auto* s : { &low, &high, &shift }) s->prepare (rate / tick, 0.03);
    whiten.prepare (rate / tick, 0.04);
    thaw.prepare (rate / tick, 0.08);

    // It rises quickly, so that a new note isn't lifted as if it were still weak.
    loudnessRise = (float) onePoleCoefficient (0.01, rate);
    loudnessFall = (float) onePoleCoefficient (0.04, rate);
}

void BandVocoder::reset (const Settings& s)
{
    low.snap ((float) s.lowHz);
    high.snap ((float) s.highHz);
    shift.snap ((float) std::exp2 (s.shiftSemitones / 12.0));
    whiten.snap (s.whiten);
    thaw.snap (s.isFrozen ? 0.0f : 1.0f);
    isDesigned = false;
    voiceBank.reset();
    leftBank.reset();
    rightBank.reset();
    envelope.fill (0.0f);
    loudness.fill (0.0f);
    gain.fill (0.0f);
    gainStep.fill (0.0f);
    for (auto& level : shown) level = 0;
}

void BandVocoder::beginTick (const Settings& s)
{
    low.setTarget ((float) s.lowHz);
    high.setTarget ((float) s.highHz);
    shift.setTarget ((float) std::exp2 (s.shiftSemitones / 12.0));
    whiten.setTarget (s.whiten);
    const float evenness = whiten.next();

    // A freeze takes hold at once and lets go gently.
    if (s.isFrozen) thaw.snap (0.0f);
    else thaw.setTarget (1.0f);
    const float follow = thaw.next();
    rise = follow * follow * (float) onePoleCoefficient (s.attackSeconds, sampleRate);
    fall = follow * follow * (float) onePoleCoefficient (s.releaseSeconds, sampleRate);

    if (! isDesigned || voiceDesign.numBands != s.bands || low.isMoving() || high.isMoving() || shift.isMoving())
    {
        const double lowest = low.next(), highest = high.next(), factor = shift.next();
        voiceDesign.set (s.bands, lowest, highest, sampleRate);
        soundDesign.set (s.bands, lowest * factor, highest * factor, sampleRate);
        isDesigned = true;
    }

    for (int group = 0; group < voiceDesign.numGroups(); ++group)
    {
        const auto g = (std::size_t) group;
        std::array<float, 4> level, played, wanted {};
        envelope[g].store (level.data());
        loudness[g].store (played.data());

        for (std::size_t lane = 0; lane < 4; ++lane)
        {
            const auto band = g * 4 + lane;
            if (band >= (std::size_t) s.bands) break;
            const float even = fastLog2 (std::max (softest, played[lane])), plain = std::log2 (usual);
            wanted[lane] = makeup * level[lane] * fastExp2 (-(plain + (even - plain) * evenness));
            shown[band].store (level[lane], std::memory_order_relaxed);
        }

        gainStep[g] = (Float4::load (wanted.data()) - gain[g]) * (1.0f / tick);
    }
}

void BandVocoder::process (const float* voice, float* left, float* right, const Settings& s, int within, int numSamples)
{
    if (within == 0) beginTick (s);
    const int groups = voiceDesign.numGroups();

    for (int n = 0; n < numSamples; ++n)
    {
        const Float4 spoken = voice[n], fromLeft = left[n], fromRight = right[n];
        Float4 sumLeft = 0.0f, sumRight = 0.0f;

        for (int group = 0; group < groups; ++group)
        {
            const auto g = (std::size_t) group;
            const Float4 now = abs (voiceBank.process (spoken, voiceDesign, group));
            envelope[g] += whereLess (envelope[g], now, rise, fall) * (now - envelope[g]);

            const Float4 l = leftBank.process (fromLeft, soundDesign, group), r = rightBank.process (fromRight, soundDesign, group);
            const Float4 played = Float4 (0.5f) * (abs (l) + abs (r));
            loudness[g] += whereLess (loudness[g], played, loudnessRise, loudnessFall) * (played - loudness[g]);
            gain[g] += gainStep[g];
            sumLeft += l * gain[g];
            sumRight += r * gain[g];
        }

        alignas (16) std::array<float, 4> a, b;
        sumLeft.store (a.data());
        sumRight.store (b.data());
        left[n] = (a[0] + a[1]) + (a[2] + a[3]);
        right[n] = (b[0] + b[1]) + (b[2] + b[3]);
    }
}
}
