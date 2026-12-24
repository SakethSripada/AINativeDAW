#pragma once

#include "ui/support/PickerRequest.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace daw::ui
{
/** What a component may ask of the window that it is in. Views are moved between windows, so none of
    them keeps one or looks for a parent of its own. */
struct WindowServices
{
    virtual ~WindowServices() = default;

    /** Carries something, such as a sound, until it is let go over whatever takes it. */
    virtual void startDrag (const juce::var& /*what*/, juce::Component& /*from*/, const juce::ScaledImage& /*picture*/) {}

    /** Whether what is dragged now comes from the program, and not from a folder outside. */
    virtual bool isCarrying() const                                         { return false; }

    /** A sentence for the line at the bottom. */
    virtual void hint (const juce::String& /*text*/, bool /*isProblem*/)    {}

    /** A small box that points at a part of the screen, to be answered or left by clicking elsewhere. */
    virtual void prompt (std::unique_ptr<juce::Component> /*content*/, juce::Rectangle<int> /*screenArea*/) {}

    /** Lets the user choose a sound, an effect or an input, and puts it where the request says. */
    virtual void pick (const PickerRequest&)                                {}
};

/** Those of the window around a component. Outside any window they do nothing. */
WindowServices& servicesOf (juce::Component&);
}
