#include "DrumLoop.h"
#include "SampleTests.h"
#include "dsp/devices/slicer/Slicer.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Type = NoteEvent::Type;

namespace
{
Factory slicerPlaying (std::shared_ptr<const SliceSource> source)
{
    return [source]
    {
        auto device = SlicerDevice::create();
        static_cast<SlicerDevice&> (*device).setSource (source);
        return device;
    };
}

std::vector<float> render (Processor& device, std::vector<NoteEvent> events, std::size_t length)
{
    Stereo audio (length);
    run (device, audio, 256, events);
    return audio.left;
}
}

TEST_CASE ("slicer passes the common checks", "[slicer]")
{
    checkCommon (slicerPlaying (SliceSource::analyse (DrumLoop::make (2, 4).buffer())));

    const auto tone = SliceSource::analyse (makeSineSample (200, 48000, 40.0, 0.25));
    const std::string_view unsteady[] { "pitch" };
    const Setting settings[] { { "sliceMode", 3 }, { "baseNote", 48 }, { "filterType", 2 }, { "cutoff", 800 } };
    checkNoClicks (slicerPlaying (tone), unsteady, settings);
}

TEST_CASE ("slices played in order give back the recording", "[slicer]")
{
    for (unsigned seed : { 1u, 2u, 7u })
    {
        const auto loop = DrumLoop::make (seed);
        const auto source = SliceSource::analyse (loop.buffer());
        const auto slices = findSlices (*source, {});
        REQUIRE (slices.size() >= loop.hits.size() * 8 / 10);

        auto device = prepared (slicerPlaying (source), { loop.sampleRate, 512 });
        set (*device, "velocity", 0);
        std::vector<NoteEvent> events;

        for (std::size_t i = 0; i < slices.size(); ++i)
            events.push_back ({ Type::on, (int) slices[i].start, (int) i, 36.0f + (float) i });

        const auto output = render (*device, events, loop.audio.size());
        const auto fadeIn = (std::int64_t) (0.0002 * loop.sampleRate) + 2, fadeOut = (std::int64_t) (0.003 * loop.sampleRate) + 2;
        float worst = 0;

        for (auto& slice : slices)
            for (auto i = slice.start + fadeIn; i < slice.end - fadeOut; ++i)
                worst = std::max (worst, std::abs (output[(std::size_t) i] - loop.audio[(std::size_t) i]));

        CHECK (20 * std::log10 (worst + 1.0e-10f) < -100.0);
    }
}

TEST_CASE ("slice settings and edits decide where the cuts are", "[slicer]")
{
    // Two bars at 120 BPM, after the analysis has guessed the tempo.
    auto source = std::make_shared<SliceSource> (*SliceSource::analyse (makeSineSample (100, 48000, 4.0)));
    source->beatsPerMinute = 120;

    CHECK (findSlices (*source, { .mode = SliceMode::grid, .gridBeats = 0.5 }).size() == 16);
    CHECK (findSlices (*source, { .mode = SliceMode::grid, .gridBeats = 1 })[3].start == 72000);
    CHECK (findSlices (*source, { .mode = SliceMode::equal, .parts = 5 }).size() == 5);
    CHECK (findSlices (*source, { .mode = SliceMode::manual }).size() == 1);

    std::string error;
    const auto edits = SliceEdits::parse ("+1.25 +0.020833 -0.5002", error);
    REQUIRE (edits != nullptr);
    CHECK (edits->toString() == "+1.25 +0.020833 -0.5002");
    const auto manual = findSlices (*source, { .mode = SliceMode::manual }, *edits);
    REQUIRE (manual.size() == 3);
    CHECK (manual[1].start == 1000);
    CHECK (manual[1].end == 60000);
    CHECK (manual[2].end == 192000);
    CHECK (findSlices (*source, { .mode = SliceMode::grid, .gridBeats = 1 }, *edits).size() == 8 + 2 - 1);

    // More slices as the sensitivity rises, and fewer with a longer minimum.
    const auto loop = SliceSource::analyse (DrumLoop::make (5).buffer());
    std::size_t previous = 0;

    for (float sensitivity : { 0.0f, 25.0f, 50.0f, 75.0f, 100.0f })
    {
        const auto count = findSlices (*loop, { .sensitivity = sensitivity }).size();
        CHECK (count >= previous);
        previous = count;
    }

    CHECK (findSlices (*loop, { .shortestSeconds = 0.4 }).size() < findSlices (*loop, {}).size());
}

TEST_CASE ("slices never click", "[slicer]")
{
    // Equal parts cut a sine at arbitrary phases. Each slice also cuts off the one before it.
    const auto source = SliceSource::analyse (makeSineSample (110, 48000, 2.0));
    auto device = prepared (slicerPlaying (source));
    set (*device, "sliceMode", 2);
    set (*device, "fadeIn", 3);
    std::vector<NoteEvent> events;

    for (int i = 0; i < 30; ++i)
        events.push_back ({ Type::on, i * 2777, i, 36.0f + (float) (i * 7 % 16) });

    const auto output = render (*device, events, 96000);
    INFO ("roughness " << roughness (output));
    CHECK (roughness (output) < 0.002f);
}

TEST_CASE ("tweaks and slides change one slice", "[slicer]")
{
    auto source = SliceSource::analyse (makeSineSample (200, 48000, 8.0));
    auto device = prepared (slicerPlaying (source));
    const auto edits = device->prepareData (0, "2.0833:pitch=12,gain=-6.0206");
    REQUIRE (edits.data != nullptr);
    device->setData (0, edits.data);
    set (*device, "sliceMode", 2);
    set (*device, "parts", 4);
    set (*device, "velocity", 0);

    auto output = render (*device, { { Type::on, 0, 1, 37 } }, 40000);
    CHECK (std::abs (centsBetween (measureHz (std::span (output).subspan (4000, 32000), 48000, 400), 400)) < 0.01);
    CHECK (*std::max_element (output.begin(), output.end()) < 0.26f);

    device->reset();
    output = render (*device, { { Type::on, 0, 1, 36 }, { Type::slide, 10000, 1, 43, 0.8f, 0, 0.1f } }, 60000);
    const double fifth = 200 * std::exp2 (7.0 / 12.0);
    CHECK (std::abs (centsBetween (measureHz (std::span (output).subspan (14800, 8000), 48000, fifth), fifth)) < 0.1);

    // The song is at 120 BPM in these tests, so a 60 BPM recording plays twice as fast.
    source = std::make_shared<SliceSource> (*source);
    source->beatsPerMinute = 60;
    static_cast<SlicerDevice&> (*device).setSource (source);
    set (*device, "followTempo", 1);
    device->reset();
    output = render (*device, { { Type::on, 0, 1, 36 } }, 40000);
    CHECK (std::abs (centsBetween (measureHz (std::span (output).subspan (4000, 32000), 48000, 400), 400)) < 0.01);
}

TEST_CASE ("edited slices are written as text, and mistakes are explained", "[slicer]")
{
    const auto errorOf = [] (std::string_view text) { std::string error; CHECK (SliceEdits::parse (text, error) == nullptr); return error; };
    const auto again = [] (std::string_view text) { std::string error; const auto e = SliceEdits::parse (text, error); return e != nullptr ? e->toString() : error; };

    CHECK (again ("") == "");
    CHECK (again ("  +0.5   0.7:pitch=-2.5,pan=30,reverse  -2") == "+0.5 -2 0.7:pitch=-2.5,pan=30,reverse");
    CHECK (errorOf ("0.5").find ("write +0.5") != std::string::npos);
    CHECK (errorOf ("+0.5:pitch=2").find ("write +0.5") != std::string::npos);
    CHECK (errorOf ("0.5:pitch=90").find ("pitch=-24..24") != std::string::npos);
    CHECK (errorOf ("0.5:loud=9").find ("loud") != std::string::npos);

    std::string many;
    for (int i = 0; i < 129; ++i) many += "+" + std::to_string (i) + " ";
    CHECK (errorOf (many).find ("128") != std::string::npos);
}
