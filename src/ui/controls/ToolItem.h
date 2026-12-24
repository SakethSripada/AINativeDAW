#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace daw::ui
{
/** A control that can stand in a toolbar, and be listed in its More menu where there is no room for it. */
class ToolItem
{
public:
    virtual ~ToolItem() = default;

    /** The width it wants. */
    virtual int idealWidth() const = 0;

    /** Adds what it does to a menu. */
    virtual void addTo (juce::PopupMenu&) = 0;
};
}
