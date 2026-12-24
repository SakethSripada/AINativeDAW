#include "DeviceTests.h"
#include "Spectrum.h"
#include "dsp/core/Math.h"
#include "dsp/synth/LaneFilter.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <random>

using namespace daw::dsp;
using namespace daw::dsp::test;
using namespace daw::dsp::polysynth;
using Catch::Approx;

namespace
{
constexpr double rate = 96000;
constexpr int numTypes = (int) std::size (filterTypeNames);

/** One voice's filter, run the way the synth runs it. */
class Bench
{
public:
    Bench (FilterType t, const FilterSettings& settings, FilterKernel k = fastestFilterKernel())
        : type (t), kernel (k), memory (2, std::vector<float> (4096))
    {
        filter.start (type, memory[0], memory[1]);
        filter.setTarget (settings, rate, 1, true);
    }

    /** Heads for new settings over the next piece. */
    void moveTo (const FilterSettings& settings, int samples)       { filter.setTarget (settings, rate, samples, true); }

    void process (Stereo& audio, std::size_t start, int samples)
    {
        float buffers[4][2][72] {};
        std::copy_n (audio.left.begin() + (long) start, samples, buffers[0][0]);
        std::copy_n (audio.right.begin() + (long) start, samples, buffers[0][1]);

        if (familyOf (type) == FilterFamily::comb)
        {
            filter.processComb (buffers[0][0], buffers[0][1], samples);
        }
        else
        {
            FilterLane spare[4];
            FilterBatch batch;

            for (int i = 0; i < 4; ++i)
            {
                batch.lanes[i] = i == 0 ? &filter.lane() : &spare[i];
                batch.left[i] = buffers[i][0];
                batch.right[i] = buffers[i][1];
            }

            batch.isMoving = filter.lane().isMoving;
            batch.isDriven = true;
            kernel (familyOf (type), batch, samples);
        }

        std::copy_n (buffers[0][0], samples, audio.left.begin() + (long) start);
        std::copy_n (buffers[0][1], samples, audio.right.begin() + (long) start);
    }

    void process (Stereo& audio)
    {
        for (std::size_t start = 0; start < audio.size(); start += 64)
            process (audio, start, (int) std::min<std::size_t> (64, audio.size() - start));
    }

private:
    FilterType type;
    FilterKernel kernel;
    std::vector<std::vector<float>> memory;
    LaneFilter filter;
};

double gainDb (FilterType type, const FilterSettings& settings, double hz, float amplitude = 0.01f)
{
    auto audio = sine (hz, amplitude, rate, 65536 + 32768);
    Bench (type, settings).process (audio);
    return Spectrum (audio.left, rate, 32768).levelDb (hz) - 20.0 * std::log10 ((double) amplitude);
}

double cents (double hz, double reference)      { return 1200.0 * std::log2 (hz / reference); }

/** The frequency of the strongest partial near a guess, by the phase it gains between two windows. */
double frequencyNear (const std::vector<float>& x, double guess)
{
    const auto phaseAt = [&] (std::size_t start)
    {
        std::complex<double> sum = 0;
        constexpr std::size_t n = 16384;

        for (std::size_t i = 0; i < n; ++i)
            sum += (0.5 - 0.5 * std::cos (twoPi * (double) i / n)) * (double) x[start + i] * std::polar (1.0, -twoPi * guess * (double) (start + i) / rate);

        return std::arg (sum);
    };

    const std::size_t hop = 1024, first = x.size() - 16384 - hop;
    return guess + std::remainder (phaseAt (first + hop) - phaseAt (first), twoPi) / twoPi * rate / (double) hop;
}
}

TEST_CASE ("state variable filters cut off where they say", "[dsp][filter]")
{
    // Near the cutoff an error of half a percent in frequency is 0.043 dB at 12 dB per octave
    // and twice that at 24.
    for (float hz : { 50.0f, 1000.0f, 10000.0f, 19000.0f })
    {
        INFO ("cutoff " << hz);
        CHECK (gainDb (FilterType::lowPass12, { hz }, (double) hz) == Approx (-3.0103).margin (0.043));
        CHECK (gainDb (FilterType::highPass12, { hz }, (double) hz) == Approx (-3.0103).margin (0.043));
        CHECK (gainDb (FilterType::lowPass24, { hz }, (double) hz) == Approx (-3.0103).margin (0.087));
        CHECK (gainDb (FilterType::highPass24, { hz }, (double) hz) == Approx (-3.0103).margin (0.087));
        CHECK (gainDb (FilterType::bandPass12, { hz }, (double) hz) == Approx (0.0).margin (0.02));
        CHECK (gainDb (FilterType::bandPass24, { hz }, (double) hz) == Approx (0.0).margin (0.02));
        CHECK (gainDb (FilterType::notch, { hz }, (double) hz) < -60.0);
        CHECK (gainDb (FilterType::peak, { hz }, (double) hz) == Approx (0.0).margin (0.02));
    }

    CHECK (gainDb (FilterType::lowPass12, { 1000 }, 8000) == Approx (-36.4).margin (0.5));
    CHECK (gainDb (FilterType::lowPass24, { 1000 }, 8000) == Approx (-72.7).margin (1.0));
    CHECK (gainDb (FilterType::ladder24, { 1000 }, 8000) == Approx (-73.0).margin (1.5));
    CHECK (gainDb (FilterType::ladder24, { 1000 }, 20) == Approx (0.0).margin (0.05));
    CHECK (gainDb (FilterType::ladderHigh, { 1000 }, 125) == Approx (-72.5).margin (1.5));
    CHECK (gainDb (FilterType::ladderBand, { 1000 }, 1000) == Approx (0.0).margin (0.05));
}

TEST_CASE ("the ladder whistles in tune", "[dsp][filter]")
{
    for (float hz : { 50.0f, 220.0f, 1000.0f, 3000.0f, 10000.0f })
    {
        INFO ("cutoff " << hz);
        Stereo audio (96000 * 2);
        audio.left[0] = audio.right[0] = 1.0f;
        FilterSettings settings { hz };
        settings.resonance = 1;
        Bench (FilterType::ladder24, settings).process (audio);

        CHECK (std::abs (cents (frequencyNear (audio.left, (double) hz), (double) hz)) < 3.0);
        CHECK (Spectrum (audio.left, rate, 96000).levelDb ((double) hz) > -20.0);
    }
}

TEST_CASE ("the diode ladder and the analog types whistle in tune at one level", "[dsp][filter]")
{
    for (auto type : { FilterType::diodeLow, FilterType::diodeBand, FilterType::analogLow12, FilterType::analogLow24, FilterType::analogBand, FilterType::analogHigh })
        for (float hz : { 50.0f, 220.0f, 1000.0f, 3000.0f, 10000.0f })
        {
            INFO (filterTypeNames[(int) type] << ", cutoff " << hz);
            Stereo audio (96000 * 3);
            audio.left[0] = audio.right[0] = 1.0f;
            FilterSettings settings { hz };
            settings.resonance = 1;
            Bench (type, settings).process (audio);

            const double level = Spectrum (audio.left, rate, 192000).levelDb ((double) hz);
            CHECK (std::abs (cents (frequencyNear (audio.left, (double) hz), (double) hz)) < 3.0);
            CHECK (level > -14.0);
            CHECK (level < 3.0);
        }
}

TEST_CASE ("the analog types are flat without resonance, and squash it when loud", "[dsp][filter]")
{
    CHECK (gainDb (FilterType::analogLow12, { 1000 }, 1000) == Approx (-3.0103).margin (0.1));
    CHECK (gainDb (FilterType::analogLow24, { 1000 }, 1000) == Approx (-3.0103).margin (0.1));
    CHECK (gainDb (FilterType::analogHigh, { 1000 }, 125) == Approx (-36.2).margin (0.5));
    CHECK (gainDb (FilterType::diodeLow, { 1000 }, 20) == Approx (0.0).margin (0.5));
    CHECK (gainDb (FilterType::diodeLow, { 1000 }, 8000) < -50.0);

    FilterSettings settings { 1000 };
    settings.resonance = 0.8f;
    for (auto type : { FilterType::analogLow12, FilterType::diodeLow })
        CHECK (gainDb (type, settings, 1000, 0.001f) > gainDb (type, settings, 1000, 1.0f) + 3.0);
}

TEST_CASE ("combs resonate at the cutoff", "[dsp][filter]")
{
    for (auto type : { FilterType::combPlus, FilterType::combMinus })
        for (float morph : { 0.0f, 0.4f })
            for (float hz : { 55.0f, 440.0f, 2000.0f })
            {
                // Too high a note in a dulled loop is gone before its pitch can be measured.
                if (morph > 0.0f && hz > 1000.0f)
                    continue;

                INFO (filterTypeNames[(int) type] << ", cutoff " << hz << ", morph " << morph);
                Stereo audio (48000);
                audio.left[0] = audio.right[0] = 1.0f;
                FilterSettings settings { hz };
                settings.resonance = 1;
                settings.morph = morph;
                Bench (type, settings).process (audio);
                CHECK (std::abs (cents (frequencyNear (audio.left, (double) hz), (double) hz)) < 3.0);
            }
}

TEST_CASE ("filters stay bounded while the cutoff moves at audio rate", "[dsp][filter]")
{
    for (int t = 0; t < numTypes; ++t)
        for (double modulationHz : { 30.0, 440.0, 5000.0 })
            for (bool isNoise : { false, true })
            {
                INFO (filterTypeNames[t] << ", cutoff moving at " << modulationHz << " Hz, " << (isNoise ? "noise" : "sine"));
                auto audio = isNoise ? noise (1.0f, 48000) : sine (300.0, 1.0f, rate, 48000);
                FilterSettings settings { 632.0f };
                settings.resonance = 1;
                Bench bench ((FilterType) t, settings);

                for (std::size_t i = 0; i < audio.size(); ++i)
                {
                    settings.cutoffHz = (float) (632.0 * std::pow (31.6, std::sin (twoPi * modulationHz * (double) i / rate)));
                    bench.moveTo (settings, 1);
                    bench.process (audio, i, 1);
                }

                float peak = 0;
                for (float x : audio.left)
                    peak = std::max (peak, std::isfinite (x) ? std::abs (x) : 1.0e9f);

                CHECK (gainToDb (peak) < 18.0f);
                CHECK (peak > 0.01f);
            }
}

TEST_CASE ("both builds of the filter kernel agree", "[dsp][filter]")
{
    for (int t = 0; t < numTypes; ++t)
    {
        INFO (filterTypeNames[t]);
        FilterSettings settings { 800.0f };
        settings.resonance = 0.6f;
        settings.driveDb = 6;
        settings.morph = 0.3f;
        auto a = noise (0.5f, 9600), b = a;
        Bench ((FilterType) t, settings, baselineFilterKernel()).process (a);
        Bench ((FilterType) t, settings, fastestFilterKernel()).process (b);
        CHECK (differenceDb (a, b) < -90.0);
    }
}
