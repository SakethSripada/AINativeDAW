#pragma once

#include "ui/support/Hint.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
/** A push button or toggle with an icon, a word or both. Active toggles turn bone. */
class Button final : public juce::Button, public HintSource
{
public:
    enum class Face { solid, ghost };       // ghost shows its face only under the pointer

    Button (juce::String name, Icon, juce::String label = {}, Face = Face::ghost);

    void setLabel (juce::String l)          { label = std::move (l); setTitle (label); repaint(); }
    void setIconSize (float s)              { iconSize = s; repaint(); }
    void setFilledIcon (bool f)             { filled = f; repaint(); }
    void setIconColour (juce::Colour c)     { iconColour = c; repaint(); }
    void setOnColour (juce::Colour c)       { onColour = c; repaint(); }

    /** Why the button can't be used, shown in the hint bar while it is disabled. */
    void setReasonWhenDisabled (juce::String r)     { reason = std::move (r); }

    int idealWidth() const;

    void paintButton (juce::Graphics&, bool isOver, bool isDown) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    Icon icon;
    juce::String label, reason;
    Face face;
    float iconSize = 14.0f;
    bool filled = false;
    juce::Colour iconColour, onColour = colour::on;
};

/** Draws a mute or solo toggle for rows that have no component for each. The outline says that
    another track's solo has silenced this one. */
void drawLetterToggle (juce::Graphics&, juce::Rectangle<int> area, const char* letter, bool isOn, juce::Colour onColour, bool isHovered, bool isOutlined, bool isOnCurrentRow = false);

/** The ring that marks keyboard focus. Mouse clicks don't show it. */
void drawFocusRing (juce::Graphics&, const juce::Component&, juce::Rectangle<float> around, float radius = size::radiusControl);
}
