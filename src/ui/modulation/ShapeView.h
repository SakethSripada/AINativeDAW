#pragma once

#include "modulation/Modulator.h"
#include "ui/controls/CurveEditor.h"
#include "ui/devices/ShownDevice.h"

namespace daw::ui
{
/** What a modulator does over time, with a mark at the right for where it is now. The cycle of a custom LFO
    and the values of steps are drawn into it. */
class ShapeView final : public juce::Component, public HintSource
{
public:
    explicit ShapeView (ShownDevice& modulator);

    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    std::vector<float> steps() const;
    /** More steps repeat the ones there are. */
    void setNumSteps (int);

private:
    ShownDevice& device;
    CurveEditor cycle { "Shape of one cycle" };
    std::vector<float> values;              // of the parameters, to notice a change
    juce::String text;                      // of the curve or steps
    juce::Path line;
    std::vector<float> trail;               // the last seconds, for those that follow something
    float now = 0;
    std::vector<float> drawnSteps;          // while they are drawn
    int hoveredStep = -1, lastDrawn = 0;

    static constexpr int nowWidth = 12;
    juce::Rectangle<float> graph() const    { return getLocalBounds().toFloat().withTrimmedRight (nowWidth).reduced (4.0f, 6.0f); }
    float yOf (float level) const;          // from the lowest to the highest value
    float lowest() const;
    juce::String textOfData() const;
    void makeLine();
    float shapeAt (double x) const;
    void drawTo (juce::Point<float>);
    int stepAt (float x) const;
};
}
