#pragma once

#include "dsp/devices/steps/StepLanes.h"
#include "ui/devices/ShownDevice.h"
#include "ui/support/Hint.h"

namespace daw::ui
{
/** The rows of the step effects, to be drawn into with the mouse. A row that is shorter than the longest
    goes round on its own, which is drawn faintly. Its name opens a menu with the length and more. */
class StepRows final : public juce::Component, public HintSource
{
public:
    explicit StepRows (ShownDevice& d) : device (d)         { setOpaque (true); }

    void refresh();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override     { setHovered (cellAt (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override       { setHovered ({}); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    /** Of a step, for tests. */
    juce::Rectangle<int> cell (int row, int step) const;

private:
    static constexpr int numRows = (int) dsp::steps::numLanes, usualLength = 16, nameWidth = 58, gap = 3;

    struct Row
    {
        std::string text = "?";
        std::vector<float> values;
    };

    struct Cell
    {
        int row = -1, step = -1;                            // a step of -1 is the name
        bool operator== (const Cell&) const = default;
    };

    ShownDevice& device;
    std::array<Row, dsp::steps::numLanes> rows;
    Cell hovered;
    int playing = 0;                                        // the step of the song, from 1
    std::optional<Cell> pressed;
    float painted = 0;                                      // what a drag leaves behind in a row of switches

    juce::Rectangle<int> rowArea (int row) const;
    Cell cellAt (juce::Point<int>) const;
    void setHovered (Cell);
    float valueAt (int row, int y) const;
    int numColumns() const;
    void apply (int row, const std::vector<float>&, const juce::String& label);
    void showMenu (int row);
    void drawCell (juce::Graphics&, int row, int step) const;
    void drawAt (Cell from, Cell to, int y);
};
}
