#include "commands/SessionFixture.h"
#include "model/Patterns.h"
#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace daw;
using Catch::Approx;

namespace
{
struct Fixture : test::SessionFixture
{
    te::AudioTrack& track (int index)       { return *te::getAudioTracks (session.project().edit())[index]; }
};
}

TEST_CASE_METHOD (Fixture, "notes keep their time behind a device with automation", "[modulation]")
{
    run ("t = track.add('Keys'); clip.add(t, at=1, len=1bar, notes='C4@1.5 D4@1.75 E4@2 F4@2.5 G4@3 C4@3.25 D4@3.5 E4@4 F4@4.75'); d = device.add(t, 'utility'); automation.set(d.gain, '1=-6dB 2=0dB')");
    auto& list = track (0).pluginList;
    list.insertPlugin (session.project().edit().getPluginCache().createNewPlugin (test::NoteProbe::xmlTypeName, {}), -1, nullptr);

    const int blockSize = GENERATE (64, 512, 2048);
    const auto events = render (session.project(), { .blockSize = blockSize });
    const auto pattern = patterns::all (session.project()).front();
    const auto notes = patterns::notesIn (session.project(), pattern).begin()->second;
    REQUIRE (events.size() == notes.size());

    for (std::size_t i = 0; i < events.size(); ++i)
        CHECK (events[i].seconds == Approx (notation::toBeats (notes[i].start) * 0.5).margin (0.0001));
}

TEST_CASE_METHOD (Fixture, "playing automation and modulation leaves the saved project as it was", "[modulation]")
{
    run ("t = track.add('Keys'); clip.add(t, at=1, len=1bar, notes='1'); a = device.add(t, 'utility'); a.gain = -6dB; b = device.add(t, 'filter'); b.cutoff = 1kHz\n"
         "automation.set(a.gain, '1=-60dB 2=0dB'); automation.set(t.vol, '1=-60dB 1.3=0dB')");

    auto* lfo = track (0).getModifierList()->insertModifier (juce::ValueTree (te::IDs::LFO), 0, nullptr).get();
    REQUIRE (lfo != nullptr);
    auto* cutoff = session.project().device (2)->getAutomatableParameterByID ("cutoff").get();
    REQUIRE (cutoff != nullptr);
    cutoff->addModifier (*lfo, 0.4f);
    runMessages();

    const auto before = flushed();
    renderAudio (session.project());
    CHECK (cutoff->getCurrentValue() != cutoff->getCurrentExplicitValue());
    runMessages();
    CHECK (firstDifference (before, flushed()) == "");

    // Changing the knob while it is modulated writes what the knob was set to.
    run ("d2.cutoff = 2kHz");
    CHECK (get ("d2.cutoff") == "d2.cutoff=2000Hz");
    CHECK ((float) session.project().device (2)->state.getChildWithName ("DAW_VALUES")["cutoff"] == Approx (2000.0f));
}

TEST_CASE_METHOD (Fixture, "a send that moves is smooth and the same in blocks of any size", "[modulation]")
{
    juce::TemporaryFile file (".wav");
    test::writeConstant (file.getFile(), 0.5f, 44100);
    run ("t = track.add('Tone'); audio.add(t, '" + file.getFile().getFullPathName().toStdString() + "', at=1); r = track.add('Room'); s = send.add(t, r); s.level = -6dB; t.vol = -100dB; s.pre = on\n");

    // The first starts at the bottom at once, the second goes there within a beat, and the last jumps.
    run (GENERATE ("m = mod.add(t1, lfo); m.length = 1/8; mod.route(m, d1.level, 40%)", "automation.set(d1.level, '1=0dB 1.3=-60dB 1.4=0dB')",
                   "m = mod.add(t1, lfo); m.shape = Square; m.smooth = 0ms; mod.route(m, d1.level, 40%)"));

    const auto expected = renderAudio (session.project(), { .blockSize = 64, .bitDepth = 32 });
    CHECK (expected.getMagnitude (0, 0, 40000) > 0.2f);
    float step = 0;
    for (int i = 201; i < 40000; ++i) step = std::max (step, std::abs (expected.getSample (0, i) - expected.getSample (0, i - 1)));
    CHECK (step < 0.002f);

    for (const int blockSize : { 32, 441, 512, 2048 })
    {
        const auto audio = renderAudio (session.project(), { .blockSize = blockSize, .bitDepth = 32 });
        float largest = 0;
        for (int i = 0; i < 40000; ++i) largest = std::max (largest, std::abs (audio.getSample (0, i) - expected.getSample (0, i)));
        INFO ("blocks of " << blockSize);
        CHECK (largest < 3.16e-5f);
    }
}

TEST_CASE_METHOD (Fixture, "an export with latency starts at the right place", "[modulation]")
{
    juce::TemporaryFile file (".wav");
    test::writeConstant (file.getFile(), 0.5f, 44100);
    run ("t = track.add('Tone'); audio.add(t, '" + file.getFile().getFullPathName().toStdString() + "', at=1)");
    const auto expected = renderAudio (session.project());
    run ("l = device.add(t1, 'limiter'); l.lookahead = 5ms");

    const auto audio = renderAudio (session.project());
    float largest = 0;
    for (int i = 0; i < 2000; ++i) largest = std::max (largest, std::abs (audio.getSample (0, i) - expected.getSample (0, i)));
    CHECK (expected.getSample (0, 1000) > 0.4f);
    CHECK (largest < 0.001f);
}
