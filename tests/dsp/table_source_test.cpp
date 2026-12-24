#include "dsp/core/Math.h"
#include "dsp/core/Random.h"
#include "dsp/synth/FactoryTables.h"
#include "dsp/synth/Formula.h"
#include "dsp/synth/TableSource.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <iostream>

using namespace daw::dsp;
using Catch::Approx;

namespace
{
double result (std::string_view text, double x = 0, double h = 0)
{
    const auto parsed = Formula::parse (text, "xh");
    INFO (text << ": " << parsed.error);
    REQUIRE (parsed.error.empty());
    return parsed.formula.run ({ x, h });
}

std::string errorIn (std::string_view text)     { return Formula::parse (text, "xh").error; }

/** The largest difference between two tables' harmonics that are within 60 dB of the loudest, in decibels. */
double worstDifference (const Wavetable& a, const Wavetable& b)
{
    REQUIRE (a.numFrames() == b.numFrames());
    const auto one = audioFromTable (a), two = audioFromTable (b);
    double worst = 0;

    for (int f = 0; f < a.numFrames(); ++f)
    {
        const auto cycle = [&] (const std::vector<float>& audio) { return Wavetable::analyze (std::span (audio).subspan ((std::size_t) (f * exportedCycle), exportedCycle)); };
        const auto x = cycle (one), y = cycle (two);
        double loudest = 0;
        for (auto& c : x) loudest = std::max (loudest, std::abs (c));
        for (std::size_t h = 1; h < x.size(); ++h)
            if (std::abs (x[h]) > loudest * 0.001) worst = std::max (worst, std::abs (20 * std::log10 (std::abs (y[h]) / std::abs (x[h]))));
    }

    return worst;
}
}

TEST_CASE ("formulas follow the rules of mathematics", "[dsp][formula]")
{
    CHECK (result ("1 + 2*3") == 7);
    CHECK (result ("(1+2)*3") == 9);
    CHECK (result ("2^3^2") == 512);
    CHECK (result ("-2^2") == -4);
    CHECK (result ("2^-1") == 0.5);
    CHECK (result ("8/4/2") == 1);
    CHECK (result ("x + 10*h", 0.5, 3) == 30.5);
    CHECK (result ("sin(pi/2) + log2(8) + e^0") == Approx (5));
    CHECK (result ("sine(.25) + tri(.25) + saw(0) + pulse(.1, .5)") == Approx (4));
    CHECK (result ("odd(h) + 10*every(h, 3)", 0, 9) == 11);
    CHECK (result ("mix(2, 4, x) + max(1, 2) + min(1, 2) + mod(-1, 4) + step(3, h)", 0.5, 3) == Approx (10));
    CHECK (result ("bump(h, 3, 1)", 0, 3) == 1);
    CHECK (result ("rand(h)", 0, 5) == result ("rand(5)"));
    CHECK (result ("rand(5)") != result ("rand(6)"));

    // What has no answer is nothing, never something that isn't a number.
    CHECK (result ("1/x") == 0);
    CHECK (result ("log2(-1) + sqrt(-1) + 2") == 2);
}

TEST_CASE ("a wrong formula says where it is wrong", "[dsp][formula]")
{
    CHECK (errorIn ("1 + * 2").find ("character 5") != std::string::npos);
    CHECK (errorIn ("(1 + 2").find ("bracket") != std::string::npos);
    CHECK (errorIn ("sin 3").find ("sin needs a bracket") != std::string::npos);
    CHECK (errorIn ("mix(1, 2)").find ("needs 3 values") != std::string::npos);
    CHECK (errorIn ("p + 1").find ("'p + 1'") != std::string::npos);
    CHECK (errorIn ("1 2").find ("left over") != std::string::npos);
    CHECK (errorIn ("").find ("at the end") != std::string::npos);
    CHECK (! errorIn (std::string (5000, '(')).empty());
    CHECK (! errorIn (std::string (5000, '-') + "1").empty());

    std::string deep = "1";
    for (int i = 0; i < 50; ++i) deep = "1+(" + deep + ")";
    CHECK (errorIn (deep).find ("inside") != std::string::npos);
}

TEST_CASE ("a table is written as partials or as a waveform", "[dsp][wavetable]")
{
    const auto partials = tableFromFormula ("partials 5: (h < 0) ");
    CHECK (partials.table == nullptr);

    const auto saw = tableFromFormula ("partials 5: 1/h^(1+x)").table, wave = tableFromFormula ("wave: saw(p)").table;
    REQUIRE (saw != nullptr);
    REQUIRE (wave != nullptr);
    CHECK (saw->numFrames() == 5);
    CHECK (wave->numFrames() == 32);

    const auto harmonics = [] (const Wavetable& t, int frame) { const auto audio = audioFromTable (t); return Wavetable::analyze (std::span (audio).subspan ((std::size_t) (frame * exportedCycle), exportedCycle)); };
    const auto first = harmonics (*saw, 0), last = harmonics (*saw, 4), drawn = harmonics (*wave, 0);
    CHECK (std::abs (first[4]) / std::abs (first[1]) == Approx (0.25).epsilon (0.001));
    CHECK (std::abs (last[4]) / std::abs (last[1]) == Approx (0.0625).epsilon (0.001));
    CHECK (std::abs (drawn[4]) / std::abs (drawn[1]) == Approx (0.25).epsilon (0.01));

    for (auto* wrong : { "1/h", "saw: p", "partials 0: 1/h", "partials 900: 1/h", "partials 2.5: 1/h", "wave: h", "partials: 0", "wave: 1" })
    {
        INFO (wrong);
        CHECK (tableFromFormula (wrong).table == nullptr);
        CHECK (! tableFromFormula (wrong).error.empty());
    }
}

TEST_CASE ("a table comes back from its own audio", "[dsp][wavetable]")
{
    for (int index : { 0, 3, 7, 20, 45 })
    {
        INFO (FactoryTables::names[(std::size_t) index]);
        const auto& table = FactoryTables::shared().table (index);
        const auto again = tableFromAudio ({ audioFromTable (table), 48000 });
        INFO (again.error);
        REQUIRE (again.table != nullptr);
        CHECK (worstDifference (table, *again.table) < 0.05);
    }

    // A file that says how long its cycles are is believed, also when 2048 would fit.
    const std::vector<float> steady = [] { std::vector<float> a (4096); for (std::size_t i = 0; i < a.size(); ++i) a[i] = (float) std::sin (twoPi * (double) i / 512); return a; }();
    CHECK (tableFromAudio ({ steady, 48000, 512 }).table->numFrames() == 8);
    CHECK (tableFromAudio ({ steady, 48000 }).table->numFrames() == 2);
}

TEST_CASE ("a file of cycles is as loud as any other table, however loud its samples are", "[dsp][wavetable]")
{
    // Two frames, the second at half the level, which is part of the sound.
    const auto peaksAt = [] (float gain)
    {
        std::vector<float> audio (4096);
        for (std::size_t i = 0; i < audio.size(); ++i) audio[i] = gain * (i < 2048 ? 1.0f : 0.5f) * (float) std::sin (twoPi * (double) i / 2048);
        const auto made = audioFromTable (*tableFromAudio ({ audio, 48000 }).table);
        return std::pair { *std::max_element (made.begin(), made.begin() + 2048), *std::max_element (made.begin() + 2048, made.end()) };
    };

    for (float gain : { 1.0e-3f, 1.0f, 100.0f, 1.0e5f })
    {
        INFO (gain);
        CHECK (peaksAt (gain).first == Approx (0.8165).epsilon (0.001));        // RMS of a full-scale saw
        CHECK (peaksAt (gain).second == Approx (0.408).epsilon (0.001));
    }

    std::vector<float> offset (4096, 0.5f);
    CHECK (tableFromAudio ({ offset, 48000 }).error == "it is silent");
}

TEST_CASE ("a formula that would take too long is refused at once", "[dsp][wavetable]")
{
    std::string sum = "0*p";
    for (int i = 0; i < 100; ++i) sum += "+sin(p*" + std::to_string (i) + ")";
    CHECK (tableFromFormula ("wave 256: " + sum).error.find ("too long for 256 frames") != std::string::npos);
    CHECK (tableFromFormula ("wave 32: " + sum).table != nullptr);
}

TEST_CASE ("cycles are cut out of a held note at any pitch", "[dsp][wavetable]")
{
    for (double hz : { 61.3, 220.0, 893.7 })
    {
        // Silence, then a saw that loses its brightness, a little out of tune with every sample rate.
        INFO (hz);
        std::vector<float> note (2000);
        for (int i = 0; i < 48000; ++i)
        {
            double sum = 0;
            for (int h = 1; h <= 12; ++h) sum += std::sin (twoPi * hz * h * i / 48000.0 + h) / h * std::exp (-0.12 * (h - 1) * i / 4800.0);
            note.push_back ((float) (0.3 * sum));
        }

        const auto made = tableFromAudio ({ note, 48000 });
        INFO (made.error);
        REQUIRE (made.table != nullptr);
        REQUIRE (made.table->numFrames() > 50);
        const auto audio = audioFromTable (*made.table);
        const auto first = Wavetable::analyze (std::span (audio).first (exportedCycle)), last = Wavetable::analyze (std::span (audio).last (exportedCycle));
        CHECK (20 * std::log10 (std::abs (first[2]) / std::abs (first[1])) == Approx (-6.02).margin (0.7));
        CHECK (20 * std::log10 (std::abs (last[4]) / std::abs (last[1])) < -30);
        CHECK (std::arg (first[1]) == Approx (std::arg (last[1])).margin (0.01));
        CHECK (std::abs (first[13]) < std::abs (first[1]) * 0.003);
    }

    std::vector<float> noise (48000);
    Random random (3);
    for (auto& x : noise) x = random.bipolar();
    CHECK (tableFromAudio ({ noise, 48000 }).error.find ("no clear pitch") != std::string::npos);
    CHECK (tableFromAudio ({ std::vector<float> (4096), 48000 }).error == "it is silent");
    CHECK (tableFromAudio ({ {}, 48000 }).table == nullptr);
}

TEST_CASE ("built-in tables have different names and sounds", "[dsp][wavetable]")
{
    // How bright each is at five places, in sixth octaves, against all the others.
    constexpr int places = 5, bands = 24;
    std::vector<std::vector<double>> shapes;

    for (std::size_t t = 0; t < FactoryTables::names.size(); ++t)
    {
        const auto& table = FactoryTables::shared().table ((int) t);
        const auto audio = audioFromTable (table);
        std::vector<double> shape;
        for (int place = 0; place < places; ++place)
        {
            const auto frame = (std::size_t) std::lround (place * (table.numFrames() - 1) / (double) (places - 1));
            const auto spectrum = Wavetable::analyze (std::span (audio).subspan (frame * exportedCycle, exportedCycle));
            std::array<double, bands> power {};
            double total = 0;
            for (std::size_t h = 1; h < 256; ++h)
            {
                power[(std::size_t) std::min (bands - 1, (int) (3 * std::log2 ((double) h)))] += std::norm (spectrum[h]);
                total += std::norm (spectrum[h]);
            }
            for (const double p : power) shape.push_back (std::max (-40.0, 10 * std::log10 (p / total + 1.0e-9)));
        }
        shapes.push_back (shape);
    }

    for (std::size_t a = 0; a < shapes.size(); ++a)
        for (std::size_t b = a + 1; b < shapes.size(); ++b)
        {
            double sum = 0;
            for (std::size_t i = 0; i < shapes[a].size(); ++i) sum += std::abs (shapes[a][i] - shapes[b][i]);
            INFO (FactoryTables::names[a] << " and " << FactoryTables::names[b]);
            CHECK (FactoryTables::names[a] != FactoryTables::names[b]);
            CHECK (sum / (double) shapes[a].size() > 1.5);
        }
}

TEST_CASE ("time to build the built-in tables", "[.benchmark]")
{
    const auto start = std::chrono::steady_clock::now();
    double slowest = 0;
    for (std::size_t t = 0; t < FactoryTables::names.size(); ++t)
    {
        const auto before = std::chrono::steady_clock::now();
        (void) FactoryTables::shared().table ((int) t);
        slowest = std::max (slowest, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - before).count());
    }
    std::cout << FactoryTables::names.size() << " tables, " << std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count() << " ms, slowest " << slowest << " ms\n";
}
