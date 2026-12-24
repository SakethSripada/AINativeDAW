#pragma once

#include "ui/devices/ParameterControls.h"

namespace daw::ui
{
/** The choices of a setting that gives a device its character, each a tile with a picture and its name. */
class ParameterTiles final : public ParameterControl, public juce::SettableTooltipClient
{
public:
    /** Draws a choice around a point, in the current color. */
    using Picture = std::function<void (juce::Graphics&, int choice, juce::Point<float> center)>;

    ParameterTiles (ShownDevice&, std::string_view id, int columns, Picture);

    void refresh() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { hovered = -1; repaint(); }
    void enablementChanged() override                       { repaint(); }

    juce::Rectangle<int> tile (int choice) const;

private:
    static constexpr int gapBetween = 6;

    const int columns;
    const Picture picture;
    int shown = 0, hovered = -1;

    int tileAt (juce::Point<int>) const;                    // or -1 between two
};
}
