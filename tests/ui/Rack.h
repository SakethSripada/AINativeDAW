#pragma once

#include "UiFixture.h"
#include "commands/Properties.h"
#include "ui/devices/DevicePanel.h"
#include "ui/devices/DevicesView.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/ShownDevice.h"
#include <catch2/catch_test_macros.hpp>

namespace daw::test
{
using namespace ui;

/** The devices of a track, shown in the dock. */
struct Rack : UiFixture
{
    explicit Rack (const std::string& devices) : UiFixture ("a = track.add('Lead')\nb = track.add('Pad')\n" + devices)
    {
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        view->state().selectTrack (1);
        view->editors().show (Editor::devices);
        frame();
    }

    DevicesView& devices()                  { return dynamic_cast<DevicesView&> (*view->editors().currentPane()); }
    DevicePanel& panel (int device)         { return *devices().panel (device); }
    DeviceView& body (int device)           { return *panel (device).body(); }
    void frame()                            { for (auto& d : view->state().scene.devicesOn (1)) if (auto* p = devices().panel (d.number)) p->refresh(); }

    float value (int device, const std::string& id)
    {
        ShownDevice shown (view->state(), device);
        return shown.value (id);
    }

    std::string text (int device, const std::string& id)
    {
        return commands::findProperty (session.project(), deviceRef (device), id)->get (session.project(), deviceRef (device));
    }

    std::vector<std::string> chain (int track)
    {
        std::vector<std::string> types;
        for (auto& d : view->state().scene.devicesOn (track)) types.push_back (d.type);
        return types;
    }

    static constexpr int left = juce::ModifierKeys::leftButtonModifier;
};
}
