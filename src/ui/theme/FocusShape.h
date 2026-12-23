#pragma once

#include "ui/theme/Theme.h"

namespace daw::ui
{
/** For a control whose focus ring should follow something other than its bounds, such as the
    circle of a knob. Others get a ring with the corners of a button. */
struct FocusShape
{
    struct Shape { juce::Rectangle<int> area; float radius; };

    virtual ~FocusShape() = default;
    virtual Shape focusShape() const = 0;
};
}
