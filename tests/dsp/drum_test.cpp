#include "LevelTools.h"
#include "SampleTests.h"
#include "dsp/devices/drum/DrumDevice.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;
using drum::Model;
using Type = NoteEvent::Type;

namespace
{
std::unique_ptr<Processor> create()     { return std::make_unique<DrumDevice>(); }

std::unique_ptr<Processor> drumOf (Model model, std::initializer_list<Setting> settings = {})
{
    auto device = prepared (create);
    set (*device, "model", (float) model);
    for (auto& s : settings) set (*device, s.id, s.value);
    device->reset();
    return device;
}

Stereo render (Processor& device, std::vector<NoteEvent> events, std::size_t length = 48000)
{
    Stereo audio (length);
    run (device, audio, 256, events);
    return audio;
}

Stereo hit (Model model, std::initializer_list<Setting> settings = {}, float velocity = 0.8f, float pitch = 60)
{
    return render (*drumOf (model, settings), { { Type::on, 0, 1, pitch, velocity } });
}

double peakDb (const Stereo& s, std::size_t from = 0)
{
    float peak = 0;
    for (std::size_t i = from; i < s.size(); ++i) peak = std::max ({ peak, std::abs (s.left[i]), std::abs (s.right[i]) });
    return gainToDb (peak);
}

double energy (std::span<const float> x)
{
    double sum = 0;
    for (float v : x) sum += (double) v * v;
    return sum;
}

/** Share of the energy between two frequencies. */
double shareBetween (const Stereo& s, double low, double high)
{
    Svf a, b;
    const auto cutLow = Svf::Coefficients::highPass (low, 0.7071, 48000), cutHigh = Svf::Coefficients::lowPass (high, 0.7071, 48000);
    std::vector<float> filtered;
    for (float x : s.left) filtered.push_back ((float) b.process (a.process (x, cutLow), cutHigh));
    return energy (filtered) / energy (s.left);
}

/** When all but a thousandth of the energy has passed, in milliseconds. */
double lengthOf (const Stereo& s)
{
    const double total = energy (s.left);
    double sum = 0;
    for (std::size_t i = 0; i < s.size(); ++i)
        if ((sum += (double) s.left[i] * s.left[i]) > 0.999 * total) return (double) i / 48.0;
    return 1000;
}
}

TEST_CASE ("every drum passes the common checks", "[drum]")
{
    for (int model = 0; model < (int) std::size (drum::models); ++model)
    {
        INFO (drum::models[(std::size_t) model]);
        checkCommon ([model] { auto device = create(); set (*device, "model", (float) model); return device; });
    }

    const Setting settings[] { { "length", 1000 }, { "width", 0 } };
    checkNoClicks (create, {}, settings);
}

TEST_CASE ("each drum has the sound of its name", "[drum]")
{
    CHECK (shareBetween (hit (Model::kick), 20, 200) > 0.7);
    CHECK (shareBetween (hit (Model::tom), 60, 300) > 0.7);
    CHECK (shareBetween (hit (Model::closedHat), 5000, 20000) > 0.8);
    CHECK (shareBetween (hit (Model::openHat), 5000, 20000) > 0.8);
    CHECK (shareBetween (hit (Model::clap), 700, 6000) > 0.7);

    const auto snare = hit (Model::snare);
    CHECK (shareBetween (snare, 100, 500) > 0.2);
    CHECK (shareBetween (snare, 1500, 16000) > 0.2);

    CHECK (lengthOf (hit (Model::openHat)) > 3.0 * lengthOf (hit (Model::closedHat)));
    CHECK (lengthOf (hit (Model::closedHat)) < 60);
    CHECK (lengthOf (hit (Model::closedHat, { { "length", 300 } })) > 2.0 * lengthOf (hit (Model::closedHat)));
}

TEST_CASE ("drums of one kind differ in more than their settings can", "[drum]")
{
    // Where the energy lies, in shares of six bands.
    const auto bandsOf = [] (Model model)
    {
        const auto audio = hit (model);
        std::vector<double> shares;
        for (double low : { 30.0, 150.0, 600.0, 2000.0, 5000.0, 9000.0 }) shares.push_back (shareBetween (audio, low, low * 2.5));
        shares.push_back (lengthOf (audio) / 500.0);
        return shares;
    };

    for (std::size_t a = 0; a < std::size (drum::models); ++a)
        for (std::size_t b = a + 1; b < std::size (drum::models); ++b)
        {
            if (drum::families[a] != drum::families[b]) continue;
            const auto one = bandsOf ((Model) a), other = bandsOf ((Model) b);
            double difference = 0;
            for (std::size_t i = 0; i < one.size(); ++i) difference += std::abs (one[i] - other[i]);
            INFO (drum::models[a] << " and " << drum::models[b] << " differ by " << difference);
            CHECK (difference > 0.08);
        }
}

TEST_CASE ("a shaker swells instead of being struck", "[drum]")
{
    const auto shaker = hit (Model::shaker), tambourine = hit (Model::tambourine);
    const auto first = [] (const Stereo& s) { return energy (std::span (s.left).first (240)) / energy (s.left); };
    CHECK (first (shaker) < 0.1);
    CHECK (first (tambourine) > first (shaker));
}

TEST_CASE ("a clap is several hands", "[drum]")
{
    const auto clap = hit (Model::clap);
    const auto loudness = [&] (double ms) { return energy (std::span (clap.left).subspan ((std::size_t) (ms * 48), 120)); };

    for (double strike : { 9.5, 19.0, 28.5 })
        CHECK (loudness (strike) > 4.0 * loudness (strike - 3.0));
}

TEST_CASE ("drums are balanced against each other at the same level", "[drum]")
{
    const std::pair<Model, double> expected[] { { Model::kick, -5.5 }, { Model::snare, -5 }, { Model::clap, -6.5 }, { Model::closedHat, -13 }, { Model::openHat, -13 },
                                                { Model::rim, -9 }, { Model::tom, -5.5 }, { Model::perc, -8.5 }, { Model::cowbell, -8.5 },
                                                { Model::boomKick, -5.5 }, { Model::punchKick, -6.5 }, { Model::acousticKick, -5.5 }, { Model::machineSnare, -5 }, { Model::crackSnare, -6.5 },
                                                { Model::looseSnare, -6 }, { Model::bigClap, -6.5 }, { Model::snap, -9 }, { Model::noiseClosedHat, -13 }, { Model::noiseOpenHat, -12 },
                                                { Model::ringingClosedHat, -13 }, { Model::ringingOpenHat, -13 }, { Model::shaker, -14 }, { Model::tambourine, -11.5 }, { Model::ride, -13.5 },
                                                { Model::crash, -9.5 } };

    for (auto [model, db] : expected)
    {
        INFO (drum::models[(std::size_t) model] << " peaks at " << peakDb (hit (model)));
        CHECK (std::abs (peakDb (hit (model)) - db) < 1.5);
        CHECK (peakDb (hit (model, { { "drive", 36 }, { "snap", 100 }, { "body", 100 }, { "noise", 100 } }, 1.0f)) < 1.5);
    }
}

TEST_CASE ("soft hits are quieter and duller", "[drum]")
{
    for (auto model : { Model::snare, Model::clap, Model::closedHat, Model::perc })
    {
        const auto soft = hit (model, {}, 0.3f), hard = hit (model, {}, 1.0f);
        INFO (drum::models[(std::size_t) model]);
        CHECK (peakDb (soft) < peakDb (hard) - 5.0);
        CHECK (shareBetween (soft, 9000, 20000) < shareBetween (hard, 9000, 20000));
        CHECK (differenceDb (hit (model, { { "velocity", 0 } }, 0.3f), hit (model, { { "velocity", 0 } }, 1.0f)) < -100.0);
    }
}

TEST_CASE ("drums follow the note", "[drum]")
{
    for (float pitch : { 48.0f, 60.0f, 67.0f })
    {
        const auto tom = hit (Model::tom, { { "length", 1000 }, { "noise", 0 } }, 0.8f, pitch);
        const double hz = 98.0 * std::exp2 ((pitch - 60.0) / 12.0);
        CHECK (std::abs (centsBetween (measureHz (std::span (tom.left).subspan (24000), 48000, hz), hz)) < 2.0);
    }

    auto device = drumOf (Model::tom, { { "length", 1000 }, { "noise", 0 } });
    const auto slid = render (*device, { { Type::on, 0, 1, 60 }, { Type::slide, 9600, 1, 72, 0.8f, 0, 0.1f } });
    CHECK (std::abs (centsBetween (measureHz (std::span (slid.left).subspan (24000), 48000, 196), 196)) < 2.0);
}

TEST_CASE ("a hit cuts off the one before without a click", "[drum]")
{
    auto device = drumOf (Model::openHat);
    const auto both = render (*device, { { Type::on, 0, 1, 60 }, { Type::on, 4800, 2, 60 } });
    const auto one = render (*drumOf (Model::openHat), { { Type::on, 4800, 2, 60 } });
    CHECK (differenceDb (both, one, 4800 + 200) < -100.0);

    device->reset();
    CHECK (peakDb (render (*device, { { Type::on, 0, 1, 60 }, { Type::allOff, 4800 } }), 4800 + 200) < -120.0);

    auto kick = drumOf (Model::kick, { { "length", 400 }, { "snap", 0 } });
    const auto choked = render (*kick, { { Type::on, 0, 1, 60 }, { Type::allOff, 4800 } });
    CHECK (roughness (std::span (choked.left).subspan (4000)) < 0.002f);
}

TEST_CASE ("in gate mode a drum ends with its note", "[drum]")
{
    const std::vector<NoteEvent> shortNote { { Type::on, 0, 1, 60 }, { Type::off, 2400, 1, 60 } };
    CHECK (peakDb (render (*drumOf (Model::openHat), shortNote), 6000) > -60.0);
    CHECK (peakDb (render (*drumOf (Model::openHat, { { "mode", 1 } }), shortNote), 6000) < -120.0);
}

TEST_CASE ("hits repeat exactly unless variation is wanted", "[drum]")
{
    const std::vector<NoteEvent> twoHits { { Type::on, 0, 1, 60 }, { Type::on, 48000, 2, 60 } };
    const auto same = [] (const Stereo& s) { return std::equal (s.left.begin(), s.left.begin() + 48000, s.left.begin() + 48000); };

    for (auto model : { Model::snare, Model::closedHat, Model::kick })
    {
        CHECK (same (render (*drumOf (model), twoHits, 96000)));
        CHECK_FALSE (same (render (*drumOf (model, { { "variation", 30 } }), twoHits, 96000)));
        CHECK (differenceDb (render (*drumOf (model, { { "variation", 30 } }), twoHits, 96000), render (*drumOf (model, { { "variation", 30 } }), twoHits, 96000)) < -140.0);
    }
}

TEST_CASE ("width leaves a mono mix unchanged", "[drum]")
{
    const auto mono = [] (float width)
    {
        const auto s = hit (Model::openHat, { { "width", width }, { "noise", 50 } });
        std::vector<float> sum;
        for (std::size_t i = 0; i < s.size(); ++i) sum.push_back (0.5f * (s.left[i] + s.right[i]));
        return 10.0 * std::log10 (energy (sum));
    };

    CHECK (std::abs (mono (0) - mono (100)) < 0.7);
    const auto wide = hit (Model::openHat, { { "width", 100 } });
    CHECK (differenceDb (wide, hit (Model::openHat, { { "width", 0 } })) > -30.0);

    const auto kick = hit (Model::kick, { { "width", 100 }, { "noise", 0 } });
    CHECK (kick.left == kick.right);
}

TEST_CASE ("notes with a pan lean to that side", "[drum]")
{
    auto left = render (*drumOf (Model::snare), { { Type::on, 0, 1, 60, 0.8f, -1.0f } });
    CHECK (energy (left.right) == 0.0);
    CHECK (energy (left.left) > 1.0);
}

TEST_CASE ("drum: reports how long every drum rings on", "[drum]")
{
    using P = drum::Parameter;

    for (float model = 0; model < (float) std::size (drum::models); ++model)
        for (float length : { 30.0f, 100.0f, 400.0f })
        {
            DrumDevice device;
            device.setParameter (P::model, model);
            device.setParameter (P::length, length);
            device.setParameter (P::variation, 100);
            device.prepare ({});

            Stereo audio (48000 * 12);
            const NoteEvent events[] { { NoteEvent::Type::on, 0, 1, 60, 1.0f }, { NoteEvent::Type::off, 1000, 1, 60 } };
            run (device, audio, 512, events);
            const double heard = lastAbove (audio, -85);
            INFO ("model " << model << " length " << length << " heard for " << heard << " s, reported " << device.tailSeconds());
            CHECK (device.tailSeconds() >= heard);
            CHECK (device.tailSeconds() < 2.5 * heard + 0.02);

            device.setParameter (P::mode, 1);
            CHECK (device.tailSeconds() < 0.05);
        }
}
