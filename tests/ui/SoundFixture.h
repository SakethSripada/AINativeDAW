#pragma once

#include "UiFixture.h"
#include "commands/Properties.h"
#include "commands/TrackSound.h"
#include "library/Catalog.h"
#include "library/Presets.h"
#include "ui/library/SoundRows.h"
#include "ui/devices/DevicesView.h"
#include <catch2/catch_test_macros.hpp>

namespace daw::test
{
using namespace daw::ui;

/** The devices of a track, with what moves them in front. */
struct Sound : UiFixture
{
    explicit Sound (const std::string& script) : UiFixture (script)
    {
        INFO (problem);
        REQUIRE (problem.empty());
        view->setVisible (true);
        view->setSize (1600, 1000);
        view->state().selectTrack (1);
        view->editors().show (Editor::devices);
        frame();
    }

    DevicesView& devices()          { return dynamic_cast<DevicesView&> (*view->editors().currentPane()); }
    ModulationPane& pane()          { return devices().modulation(); }
    Workspace& state()              { return view->state(); }

    void frame()
    {
        pane().refresh();
        for (auto& d : state().scene.devicesOn (1)) if (auto* p = devices().panel (d.number)) p->refresh();
    }

    te::AutomatableParameter& parameter (int device, const std::string& id)
    {
        const auto property = commands::findProperty (session.project(), deviceRef (device), id);
        REQUIRE (property);
        return *commands::parameterOf (session.project(), deviceRef (device), *property);
    }

    float base (int device, const std::string& id)      { return parameter (device, id).getCurrentBaseValue(); }

    std::string run (const std::string& script)
    {
        const auto done = session.run (script, {});
        return done ? std::string() : done.error().message;
    }

    ParameterKnob& knob (int device, const std::string& id)
    {
        for (auto* k : knobsIn (*devices().panel (device)))
            if (const auto key = k->modulationKey(); key && key->property == id) return *k;
        FAIL ("no knob for " << id);
        std::abort();
    }

    static std::vector<ParameterKnob*> knobsIn (juce::Component& c)
    {
        std::vector<ParameterKnob*> all;
        for (auto* child : c.getChildren())
        {
            if (auto* k = dynamic_cast<ParameterKnob*> (child)) all.push_back (k);
            for (auto* k : knobsIn (*child)) all.push_back (k);
        }
        return all;
    }
};
}
