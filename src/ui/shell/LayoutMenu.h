#pragma once

#include "ui/shell/Views.h"

/** The whole of the layout without dragging anything. */
namespace daw::ui::layoutmenu
{
/** What can be done with a view: the menu of its tab, and a part of the View menu. */
juce::PopupMenu forView (Views&, View);

/** The layouts to choose from, and what is done with the user's own. A name is asked for in the window of `owner`. */
juce::PopupMenu forLayouts (Views&, juce::Component& owner);

/** Where a view stands in the usual layout, among those that are open now. */
layout::Place usualPlace (const Views&, View);
}
