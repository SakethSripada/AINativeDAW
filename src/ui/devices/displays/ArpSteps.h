#pragma once

#include "dsp/devices/arp/ArpPattern.h"
#include "ui/devices/ShownDevice.h"
#include "ui/support/Hint.h"
#include <functional>

namespace daw::ui
{
/** The steps of an arpeggiator's pattern, each as high as it is loud. The pattern goes on behind its end, as it does
    when it is played, but fainter. */
class ArpSteps final : public juce::Component, public HintSource
{
public:
    using Steps = std::vector<dsp::arp::Step>;

    explicit ArpSteps (ShownDevice& d) : device (d)         {}

    /** As many as are shown, with room for one more step. */
    int columns() const                                     { return steps.size() < 16 ? 16 : steps.size() < 24 ? 24 : 32; }
    juce::Rectangle<int> cell (int column) const;
    const Steps& pattern() const                            { return steps; }
    const std::string& patternText() const                  { return text; }
    /** The step that sounds, from 0, or -1. */
    int sounding() const                                    { return playing - 1; }

    /** On a page that has the settings of one step, a click chooses it first. */
    void setChoosing (bool);
    int chosen() const                                      { return juce::jlimit (0, juce::jmax (0, (int) steps.size() - 1), current); }

    /** A change of the chosen step as part of a drag that somebody else began with ShownDevice::begin. */
    void changeChosen (const std::function<void (dsp::arp::Step&)>&);
    void setChosen (const std::function<void (dsp::arp::Step&)>&);

    void refresh();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override     { setHovered (stepAt (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override       { setHovered (-1); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    ShownDevice& device;
    std::string text = "?";                                 // of the pattern shown
    Steps steps;
    int hovered = -1, playing = 0, current = 0;
    bool isChoosing = false, isFirstClick = false;          // a first click only chooses
    std::optional<int> pressed;
    float startVelocity = 1;

    int numCells() const                                    { return juce::jmin (dsp::arp::Pattern::maxSteps, (int) steps.size() + 1); }     // with the plus
    int stepAt (juce::Point<int>) const;                    // -1 for none, the number of steps for the plus
    void setHovered (int);
    void apply (const Steps&);
    void showMenu (int step);
};
}
