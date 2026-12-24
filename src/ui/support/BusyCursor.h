#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace daw::ui
{
/** The wait cursor for as long as it lives, while something takes a second or two. */
struct BusyCursor
{
    BusyCursor()        { juce::MouseCursor::showWaitCursor(); }
    ~BusyCursor()       { juce::MouseCursor::hideWaitCursor(); }
};
}
