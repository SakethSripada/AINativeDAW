#pragma once

#include "ui/support/Hint.h"
#include "ui/theme/Logo.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
/** The logo in the corner of the window. It opens what belongs to the program rather than to the song. */
class LogoButton final : public juce::Button, public HintSource
{
public:
    static constexpr int width = 38;

    explicit LogoButton (std::function<juce::PopupMenu()> m) : juce::Button ("SpritzDAW"), menu (std::move (m))
    {
        setTooltip ("About SpritzDAW, settings and help");
        setHasFocusOutline (true);
        setMouseClickGrabsKeyboardFocus (false);
    }

    void clicked() override
    {
        menu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (170).withStandardItemHeight (24));
    }

    void paintButton (juce::Graphics& g, bool isOver, bool isDown) override
    {
        const auto area = getLocalBounds().toFloat();
        if (isOver || isDown) fillRounded (g, area.reduced (1.0f), color::control, size::radiusItem);
        drawLogo (g, area.withSizeKeepingCentre (logoSize(), logoSize()));
    }

    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override         { return { getTooltip(), {} }; }

private:
    std::function<juce::PopupMenu()> menu;

    float logoSize() const                              { return juce::jmin (26.0f, (float) getHeight() - 7.0f); }
};
}
