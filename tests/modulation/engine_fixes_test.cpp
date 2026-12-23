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
