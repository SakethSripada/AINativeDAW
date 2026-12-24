#include "LevelTools.h"
#include "SynthTests.h"
#include "dsp/devices/kit/KitDevice.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;

namespace
{
std::unique_ptr<Processor> make()       { return std::make_unique<KitDevice>(); }

Stereo playKeys (Processor& device, std::initializer_list<NoteEvent> events, std::size_t length = 48000)
{
    const std::vector<NoteEvent> list (events);
    return play (device, length, list);
}
}

TEST_CASE ("the drum kit passes the common checks", "[dsp][kit]")       { checkCommon (make); }

TEST_CASE ("each key of the kit plays its drum as the drum synth does", "[dsp][kit]")
{
    for (std::size_t i = 0; i < kit::numPads; ++i)
    {
        INFO (kit::pads[i].name);
        auto device = prepared (make);
        const auto audio = playKeys (*device, { on (0, 1, (float) kit::pads[i].key) });
        CHECK (rms (audio.left, 0, 4800) > 0.001);

        auto drum = prepared ([] { return std::make_unique<DrumDevice>(); });
        for (auto p : { kit::model, kit::transpose, kit::length, kit::snap, kit::body, kit::noise, kit::brightness, kit::pan, kit::level })
        {
            const auto& info = kit::parameterTable()[kit::of (i, p)];
            set (*drum, info.id.substr (info.id.find ('.') + 1), info.defaultValue);
        }
        drum->reset();
        CHECK (differenceDb (audio, playKeys (*drum, { on (0, 1, 60) })) < -100);
    }

    auto device = prepared (make);
    CHECK (rms (playKeys (*device, { on (0, 1, 24) }).left, 0, 48000) == 0.0);
}

TEST_CASE ("a closed hat cuts off the open one, and nothing else", "[dsp][kit]")
{
    const auto ringing = [] (float second, std::string_view choke = {}, float group = 0)
    {
        auto device = prepared (make);
        if (! choke.empty()) set (*device, choke, group);
        set (*device, "hat.level", -60);
        set (*device, "kick.level", -60);
        device->reset();
        return rms (playKeys (*device, { on (0, 1, 46), on (9600, 2, second) }).left, 10200, 14000);
    };

    CHECK (ringing (42) < 1.0e-5);
    CHECK (ringing (36) > 3.0e-4);
    CHECK (ringing (42, "hat.choke", 0) > 3.0e-4);
    CHECK (ringing (36, "kick.choke", 1) < 1.0e-5);
}

TEST_CASE ("the tail of the kit is that of its longest drum, and drums that are silent cost nothing", "[dsp][kit]")
{
    auto device = prepared (make);
    const double usual = device->tailSeconds();
    set (*device, "ride.length", 1000);
    CHECK (device->tailSeconds() > usual + 1);

    const auto audio = playKeys (*device, { on (0, 1, 51) }, (std::size_t) (48000 * (device->tailSeconds() + 0.5)));
    CHECK (rms (audio.left, (std::size_t) (48000 * device->tailSeconds()), audio.size()) < 1.0e-5);
}

TEST_CASE ("a drum that was silent starts with the level and pan it has now", "[dsp][kit]")
{
    const auto peakAfter = [] (std::string_view id, float value)
    {
        auto device = prepared (make);
        (void) playKeys (*device, {}, 4800);
        set (*device, id, value);
        (void) playKeys (*device, {}, 48000);
        const auto audio = playKeys (*device, { on (0, 1, 38) }, 480);
        return std::pair (rms (audio.left, 0, 480), rms (audio.right, 0, 480));
    };
    CHECK (peakAfter ("snare.level", -60).first == 0.0);
    CHECK (peakAfter ("snare.pan", 100).first < 1.0e-6);
    CHECK (peakAfter ("snare.pan", 100).second > 0.05);
}
