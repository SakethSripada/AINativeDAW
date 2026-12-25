#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace daw::ui
{
/** For a menu that opens at the pointer: right of it and below wherever that fits, on every part of the screen. */
inline juce::PopupMenu::Options menuAtPointer()
{
    return juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (1, 1).withPosition (juce::Desktop::getMousePosition()));
}
}
