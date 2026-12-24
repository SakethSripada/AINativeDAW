#pragma once

#include "UiFixture.h"
#include "ui/devices/DevicePanel.h"
#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/frame/DeviceFrame.h"
#include <catch2/catch_test_macros.hpp>

namespace daw::test
{
using namespace ui;

/** One device in its frame, as its window shows it. */
struct FaceBench : UiFixture
{
    explicit FaceBench (const std::string& type) : UiFixture ("t = track.add('One')\ndevice.add(t, '" + type + "')")
    {
        INFO (problem);
        REQUIRE (problem.empty());
        frame = std::make_unique<DeviceFrame> (view->state(), *view->state().scene.device (1));
        frame->setSize (frame->idealSize().x, frame->idealSize().y);
        frame->refresh();
    }

    ~FaceBench()                                { frame.reset(); }

    float value (std::string_view id)       { ShownDevice d (view->state(), 1); return d.value (id); }
    te::Plugin& plugin()                    { return *session.project().device (1); }
    void run (const std::string& script)    { const auto done = session.run (script, {}); INFO ((done ? std::string() : done.error().message)); REQUIRE (done); frame->refresh(); }

    DeviceFace& face()                      { return dynamic_cast<DeviceFace&> (*frame->simplePage()); }
    template <class Type> Type& display()   { return *find<Type> (*frame); }

    std::unique_ptr<DeviceFrame> frame;
};

struct Placed { std::string id; juce::Rectangle<int> area; };

/** The controls that can be seen, in the coordinates of `root`. */
inline void collect (juce::Component& root, juce::Component& parent, std::vector<Placed>& placed)
{
    for (auto* child : parent.getChildren())
    {
        if (! child->isVisible()) continue;
        const auto area = root.getLocalArea (child, child->getLocalBounds());
        if (auto* control = dynamic_cast<ParameterControl*> (child)) placed.push_back ({ control->id, area });
        else if (dynamic_cast<DeviceDisplay*> (child) != nullptr)    placed.push_back ({ "a display", area });
        else if (dynamic_cast<SidechainChoice*> (child) != nullptr)  placed.push_back ({ "sidechain", area });
        else collect (root, *child, placed);
    }
}

/** A control may stand on a drawing, if it does so completely. */
inline void checkPlaces (juce::Component& root)
{
    std::vector<Placed> placed;
    collect (root, root, placed);
    REQUIRE_FALSE (placed.empty());
    for (std::size_t i = 0; i < placed.size(); ++i)
    {
        INFO (placed[i].id << " at " << placed[i].area.toString());
        CHECK_FALSE (placed[i].area.isEmpty());
        CHECK (root.getLocalBounds().contains (placed[i].area));
        for (std::size_t k = i + 1; k < placed.size(); ++k)
        {
            INFO ("and " << placed[k].id << " at " << placed[k].area.toString());
            const bool standsOn = (placed[i].id == "a display") != (placed[k].id == "a display") && (placed[i].area.contains (placed[k].area) || placed[k].area.contains (placed[i].area));
            CHECK ((standsOn || ! placed[i].area.intersects (placed[k].area)));
        }
    }
}
}

