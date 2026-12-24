#pragma once

#include "dsp/devices/arp/ArpPattern.h"
#include "ui/devices/ShownDevice.h"
#include "ui/support/Hint.h"

namespace daw::ui
{
/** The steps of an arpeggiator's pattern. */
class ArpSteps final : public juce::Component, public HintSource
{
public:
    explicit ArpSteps (ShownDevice& d) : device (d)         { setOpaque (true); }

    void refresh();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override     { setHovered (stepAt (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override       { setHovered (-1); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    using Steps = std::vector<dsp::arp::Step>;

    ShownDevice& device;
    std::string text = "?";                                 // of the pattern shown
    Steps steps;
    int hovered = -1, playing = 0;
    std::optional<int> pressed;
    float startVelocity = 1;

    int numCells() const                                    { return juce::jmin (dsp::arp::Pattern::maxSteps, (int) steps.size() + 1); }     // with the plus
    juce::Rectangle<int> cell (int) const;
    int stepAt (juce::Point<int>) const;                    // -1 for none, the number of steps for the plus
    void setHovered (int);
    void apply (const Steps&);
    void showMenu (int step);
};
}
