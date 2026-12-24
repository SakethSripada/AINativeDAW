#pragma once

#include "ui/devices/ParameterControls.h"

namespace daw::ui
{
/** The shapes that a band can have, as small pictures side by side. The one it has is lit in the color of the band. */
class EqShapes final : public ParameterControl, public juce::SettableTooltipClient
{
public:
    EqShapes (ShownDevice&, std::string_view id, juce::Colour);

    void refresh() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { hovered = -1; repaint(); }

private:
    const juce::Colour bandColor;
    int shown = 0, hovered = -1;

    /** The cells follow the order in which one looks for them, from low to high. */
    juce::Rectangle<int> cell (int place) const;
    int placeAt (int x) const;
};

/** The bands in use as numbered dots, and a plus for another one. */
class EqBandTabs final : public juce::Component, public HintSource
{
public:
    EqBandTabs();

    std::function<void (int band)> onChoose;
    std::function<void()> onAdd;

    void show (std::vector<int> used, int current);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    juce::Rectangle<int> cell (int place) const;                // the plus comes after the last band

private:
    std::vector<int> bands;
    int chosen = -1;

    int placeAt (int x) const;                                  // or -1
};
}
