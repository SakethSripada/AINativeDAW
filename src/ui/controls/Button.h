#pragma once

#include "ui/controls/ToolItem.h"
#include "ui/support/Hint.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
/** A push button or toggle with an icon, a word or both. Active toggles turn bone. */
class Button : public juce::Button, public HintSource, public ToolItem
{
public:
    /** Ghost shows its face only under the pointer, and so does a cell of a sunk group. Lit is for
        the keys of the top bar, which lie flat: one that is on glows in the color of what is on. */
    enum class Face { solid, ghost, cell, lit };

    Button (juce::String name, Icon, juce::String label = {}, Face = Face::ghost);

    void setLabel (juce::String l)          { if (l == label) return; label = std::move (l); setTitle (label.isEmpty() ? getName() : label); repaint(); }
    void setIcon (Icon i)                   { if (std::exchange (icon, i) != i) repaint(); }
    void setIconSize (float s)              { iconSize = s; repaint(); }
    void setIconAfterLabel (bool a)         { isIconLast = a; repaint(); }     // for a chevron that says a menu opens
    void setHeading (bool h)                { isHeading = h; repaint(); }      // its label names what stands below it
    void setFilledIcon (bool f)             { filled = f; repaint(); }
    void setIconColor (juce::Colour c)      { iconColor = c; repaint(); }
    void setOnColor (juce::Colour c)        { onColor = c; repaint(); }

    /** How strongly a lit key that is on glows, up to 1. */
    void setGlow (float g)                  { if (std::exchange (glow, g) != g) repaint(); }

    /** Why the button can't be used, shown in its tooltip and in the hint bar while it is disabled. */
    void setReasonWhenDisabled (juce::String r)     { reason = std::move (r); }

    /** A click opens this menu below the button. In the More menu of a toolbar it is a menu inside of that one. */
    void setMenu (std::function<juce::PopupMenu()>);

    int idealWidth() const override;
    void addTo (juce::PopupMenu&) override;

    void paintButton (juce::Graphics&, bool isOver, bool isDown) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;
    juce::String getTooltip() override;

private:
    Icon icon;
    juce::String label, reason;
    Face face;
    float iconSize = 14.0f, glow = 0.6f;
    bool filled = false, isIconLast = false, isHeading = false;
    juce::Colour iconColor, onColor = color::on;
    std::function<juce::PopupMenu()> makeMenu;
};

/** The ring that marks keyboard focus, for controls that draw it inside their own area. Mouse
    clicks don't show it. Buttons, dropdowns and knobs have theirs around them, from
    LookAndFeel; a component asks for that with setHasFocusOutline (true). */
void drawFocusRing (juce::Graphics&, const juce::Component&, juce::Rectangle<float> around, float radius = size::radiusControl);
}
