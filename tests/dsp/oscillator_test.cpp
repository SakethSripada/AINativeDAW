#include "DeviceTests.h"
#include "Spectrum.h"
#include "dsp/core/Math.h"
#include "dsp/core/Simd.h"
#include "dsp/resample/Halfband.h"
#include "dsp/synth/FactoryTables.h"
#include "dsp/synth/UnisonOscillator.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
constexpr double rate = 96000;

/** One pass over a table at a steady pitch. */
std::vector<float> play (OscillatorKernel kernel, const TableView& view, Warp warp, OscillatorPass pass, double hz, std::size_t length)
{
    std::vector<float> left (length + 8), right (length + 8);
    pass.increment = (std::uint32_t) std::llround (hz / rate * 0x1p32);
    pass.gainLeft = pass.gainRight = 1;
    kernel (view, warp, pass, { left.data(), right.data(), (int) length, nullptr });
    left.resize (length);
    return left;
}
}

TEST_CASE ("vector maths matches the standard library", "[dsp][simd]")
{
    double worstSine = 0, worstArc = 0, worstRoot = 0;

    for (int i = -4000; i < 4000; ++i)
    {
        const float x = (float) i * 0.00237f;
        float y[8];
        sinCycles (Float8 (x)).store (y);
        worstSine = std::max (worstSine, std::abs ((double) y[3] - std::sin (twoPi * (double) x)));
        atan (Float8 (x)).store (y);
        worstArc = std::max (worstArc, std::abs ((double) y[5] - std::atan ((double) x)));
        inverseSqrt (Float8 (x * x + 0.01f)).store (y);
        worstRoot = std::max (worstRoot, std::abs ((double) y[7] * std::sqrt ((double) (x * x + 0.01f)) - 1.0));
    }

    CHECK (worstSine < 2.0e-6);
    CHECK (worstArc < 1.0e-6);
    CHECK (worstRoot < 5.0e-7);
}

TEST_CASE ("oscillator kernels match a plain table read", "[dsp][oscillator]")
{
    const auto& table = FactoryTables::shared().table (3);
    OscillatorPass pass;
    pass.phase = 123456789;
    pass.position = 7.3f;

    for (auto kernel : { baselineOscillatorKernel(), fastestOscillatorKernel() })
    {
        const auto audio = play (kernel, table.level (3), Warp::off, pass, 441.0, 4001);
        const auto increment = (std::uint32_t) std::llround (441.0 / rate * 0x1p32);
        double worst = 0;

        for (std::size_t i = 0; i < audio.size(); ++i)
        {
            const double phase = (double) (pass.phase + (std::uint32_t) i * increment) * 0x1p-32;
            const double expected = std::lerp ((double) table.read (3, 7, phase), (double) table.read (3, 8, phase), (double) pass.position - 7.0);
            worst = std::max (worst, std::abs (expected - (double) audio[i]));
        }

        CHECK (20.0 * std::log10 (worst) < -115.0);
    }

    for (int w = 0; w <= (int) Warp::fold; ++w)
    {
        INFO ("warp " << w);
        pass.shape = warpShape ((Warp) w, 0.6f);
        const auto a = play (baselineOscillatorKernel(), table.level (4), (Warp) w, pass, 441.0, 9600);
        const auto b = play (fastestOscillatorKernel(), table.level (4), (Warp) w, pass, 441.0, 9600);
        double worst = 0;

        for (std::size_t i = 0; i < a.size(); ++i)
            worst = std::max (worst, (double) std::abs (a[i] - b[i]));

        CHECK (20.0 * std::log10 (worst) < -90.0);
    }
}

TEST_CASE ("warps leave the sound alone at zero", "[dsp][oscillator]")
{
    const auto view = FactoryTables::shared().table (0).level (4);
    OscillatorPass pass;
    pass.shape = warpShape (Warp::off, 0);
    const auto plain = play (fastestOscillatorKernel(), view, Warp::off, pass, 200.0, 9600);

    for (int w = 1; w <= (int) Warp::fold; ++w)
    {
        INFO ("warp " << w);
        pass.shape = warpShape ((Warp) w, 0);
        const auto warped = play (fastestOscillatorKernel(), view, (Warp) w, pass, 200.0, 9600);
        double worst = 0;

        for (std::size_t i = 0; i < plain.size(); ++i)
            worst = std::max (worst, (double) std::abs (plain[i] - warped[i]));

        CHECK (20.0 * std::log10 (worst) < -80.0);
    }
}

TEST_CASE ("imported cycles keep their harmonics", "[dsp][wavetable]")
{
    // Two cycles of 600 samples, not a power of two.
    std::vector<float> audio (1200);

    for (std::size_t i = 0; i < audio.size(); ++i)
    {
        const double phase = (double) i / 600.0;
        audio[i] = (float) (0.3 + 0.5 * std::sin (twoPi * phase) + 0.1 * std::cos (twoPi * 7.0 * phase));
    }

    const auto table = Wavetable::fromSpectra (Wavetable::spectraOf (audio, 600));
    REQUIRE (table->numFrames() == 2);

    for (int frame : { 0, 1 })
        for (double phase : { 0.0, 0.1, 0.37, 0.8 })
            CHECK (table->read (0, frame, phase) == Approx (0.5 * std::sin (twoPi * phase) + 0.1 * std::cos (twoPi * 7.0 * phase)).margin (1.0e-4));

    // The seventh harmonic is gone from the levels that stop at four.
    CHECK (table->read (8, 0, 0.0) == Approx (0.0).margin (1.0e-4));
}

TEST_CASE ("cycles of any length are analysed exactly and quickly", "[dsp][wavetable]")
{
    // Against the sum that defines the harmonics.
    for (std::size_t length : { 16u, 17u, 600u, 2047u, 4095u })
    {
        std::vector<float> cycle (length);
        Random random ((std::uint64_t) length);
        for (auto& x : cycle) x = random.bipolar();
        const auto found = Wavetable::analyse (cycle);
        REQUIRE (found.size() == std::min<std::size_t> (1024, (length - 1) / 2 + 1));
        double worst = 0, loudest = 0;

        for (std::size_t h = 1; h < found.size(); h += 1 + h / 8)
        {
            std::complex<double> sum = 0;
            for (std::size_t i = 0; i < length; ++i) sum += (double) cycle[i] * std::polar (1.0 / (double) length, -twoPi * (double) (h * i % length) / (double) length);
            worst = std::max (worst, std::abs (sum - found[h]));
            loudest = std::max (loudest, std::abs (sum));
        }

        INFO (length);
        CHECK (20.0 * std::log10 (worst / loudest) < -100.0);
    }

    // The most that a file may ask for. Working out each harmonic by itself took half a minute.
    const std::vector<float> wide (16383 * 256, 0.1f);
    const auto began = std::chrono::steady_clock::now();
    CHECK (Wavetable::spectraOf (wide, 16383).size() == 256);
    CHECK (std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count() < 5.0);
}

TEST_CASE ("loops play back exactly at their own rate", "[dsp][wavetable]")
{
    const auto source = noise (0.5f, 4096).left;
    const auto loop = Wavetable::fromLoop (source);
    const auto audio = play (fastestOscillatorKernel(), loop->level (0), Warp::off, {}, rate / 4096.0, 4096);
    double worst = 0;

    for (std::size_t i = 0; i < source.size(); ++i)
        worst = std::max (worst, (double) std::abs (audio[i] - source[i]));

    CHECK (20.0 * std::log10 (worst) < -110.0);
}

TEST_CASE ("every built-in table is as loud as a saw", "[dsp][wavetable]")
{
    const auto& tables = FactoryTables::shared();

    for (std::size_t t = 0; t < FactoryTables::names.size(); ++t)
        for (int frame = 0; frame < tables.table ((int) t).numFrames(); ++frame)
        {
            INFO (FactoryTables::names[t] << ", frame " << frame);
            double power = 0, sum = 0;
            float peak = 0;

            for (int i = 0; i < 2048; ++i)
            {
                const float x = tables.table ((int) t).read (0, frame, i / 2048.0);
                power += (double) (x * x);
                sum += (double) x;
                peak = std::max (peak, std::abs (x));
            }

            CHECK (10.0 * std::log10 (power / 2048.0) > -11.0);
            CHECK (10.0 * std::log10 (power / 2048.0) < -4.7);
            CHECK (std::abs (sum / 2048.0) < 1.0e-3);
            CHECK (peak < 1.45f);
        }
}

TEST_CASE ("a half-band filter going down passes the audible band and stops what would fold into it", "[dsp][resample]")
{
    for (double outputRate : { 44100.0, 48000.0 })
    {
        HalfbandIir halfband;
        halfband.prepare (20000 / (2 * outputRate), 100);

        const auto halve = [&halfband] (std::vector<float> input)
        {
            halfband.reset();
            std::vector<float> other (input), output (input.size() / 2), unused (output);
            const float* const from[] { input.data(), other.data() };
            float* const to[] { output.data(), unused.data() };
            halfband.down (from, to, (int) output.size());
            return output;
        };

        const auto gainAt = [&] (double hz)
        {
            std::vector<float> input (65536);

            for (std::size_t i = 0; i < input.size(); ++i)
                input[i] = (float) std::sin (twoPi * hz * (double) i / (2 * outputRate));

            const auto output = halve (std::move (input));
            const double folded = hz < outputRate / 2 ? hz : outputRate - hz;
            return levelAt ({ output.begin() + 16384, output.end() }, folded, outputRate);
        };

        CHECK (gainAt (1000) == Approx (0.0).margin (0.001));
        CHECK (gainAt (20000) == Approx (0.0).margin (0.001));

        for (double hz = outputRate - 20000; hz < outputRate; hz += 1234)
        {
            INFO (hz << " Hz into " << outputRate);
            CHECK (gainAt (hz) < -100.0);
        }

        // A slow ramp comes out late by the stated delay.
        std::vector<float> ramp (2000);
        for (std::size_t i = 0; i < ramp.size(); ++i)
            ramp[i] = (float) i * 0.0005f;

        CHECK (999.0 - (double) halve (std::move (ramp)).back() * 1000.0 == Approx (halfband.downDelay()).margin (0.01));
    }
}
