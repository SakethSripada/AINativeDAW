#include "UiFixture.h"
#include "ui/devices/views/ModulationView.h"
#include <catch2/catch_test_macros.hpp>
#include <set>

using namespace daw;
using namespace daw::ui;

TEST_CASE ("modulation shows the controls of its type and no others", "[ui][devices][modulation]")
{
    const std::pair<const char*, std::set<std::string>> types[]
    {
        { "Chorus",           { "shape", "sync", "rate", "depth", "delay", "voices", "spread", "lowCut", "highCut", "age" } },
        { "Ensemble",         { "sync", "rate", "depth", "delay", "spread", "lowCut", "highCut", "age" } },
        { "Dimension",        { "sync", "rate", "depth", "delay", "spread", "lowCut", "highCut", "age" } },
        { "Flanger",          { "shape", "sync", "rate", "depth", "flangerDelay", "throughZero", "feedback", "spread", "lowCut", "highCut", "age" } },
        { "Phaser",           { "shape", "sync", "rate", "center", "range", "stages", "feedback", "spread", "lowCut", "highCut" } },
        { "Vibrato",          { "shape", "sync", "pulseRate", "depth", "lowCut", "highCut", "age" } },
        { "Tremolo",          { "shape", "sync", "pulseRate", "depth", "panning", "lowCut" } },
        { "Harmonic tremolo", { "shape", "sync", "pulseRate", "depth", "panning", "lowCut" } },
        { "Rotary",           { "speed", "drive", "spread", "highCut" } },
        { "Doubler",          { "detune", "delay", "pairs", "throughZero", "spread", "lowCut", "highCut", "age" } }
    };

    daw::test::UiFixture ui { "a = track.add('Lead')\nd = device.add(a, 'modulation')" };
    REQUIRE (ui.problem.empty());
    ui.view->setSize (1600, 1000);
    ui.view->state().selectTrack (1);
    ui.view->editors().show (Editor::devices);
    auto& panel = *dynamic_cast<DevicesView&> (*ui.view->editors().currentPane()).panel (1);

    for (bool isSynced : { false, true })
        for (auto [type, expected] : types)
        {
            INFO (type << (isSynced ? " in sync" : ""));
            REQUIRE (ui.session.run ("d1.type = '" + std::string (type) + "'\nd1.sync = " + (isSynced ? "on" : "off"), {}));
            panel.refresh();

            for (auto* id : { "type", "mix", "output" }) expected.insert (id);
            if (isSynced && expected.contains ("rate")) expected.insert ("division");
            if (isSynced && expected.contains ("pulseRate")) expected.insert ("pulseDivision");

            std::set<std::string> shown;
            std::vector<juce::Component*> controls;
            for (auto* child : panel.body()->getChildren())
                if (auto* c = dynamic_cast<ParameterControl*> (child); c != nullptr && child->isVisible())
                {
                    shown.insert (std::string (c->id));
                    INFO (c->id << " " << child->getBounds().toString());
                    CHECK (panel.body()->getLocalBounds().contains (child->getBounds()));
                    CHECK_FALSE (child->getBounds().isEmpty());
                    for (auto* other : controls) CHECK_FALSE (other->getBounds().intersects (child->getBounds()));
                    controls.push_back (child);
                }

            CHECK (shown == expected);
        }
}
