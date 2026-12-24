#pragma once

#include "dsp/devices/steps/StepLanes.h"
#include "ui/devices/ShownDevice.h"
#include "ui/devices/displays/PictureLayer.h"
#include "ui/support/Hint.h"

namespace daw::ui
{
/** The rows of the step effects, to be drawn into with the mouse. A row that is shorter than the longest
    goes round on its own, which is drawn faintly. Its name opens a menu with the length and more. */
class StepRows final : public juce::Component, public HintSource, public KeepsPictures
{
public:
    explicit StepRows (ShownDevice& d) : device (d)         { setOpaque (true); }

    void refresh();
    void paint (juce::Graphics&) override;
    void release() override                                 { cells.release(); }
    void resized() override                                 { cells.invalidate(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override     { setHovered (cellAt (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override       { setHovered ({}); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    /** Where a row is, and in it a step. */
    static juce::Rectangle<int> rowIn (juce::Point<int> size, int row);
    juce::Rectangle<int> rowArea (int row) const            { return rowIn ({ getWidth(), getHeight() }, row); }
    juce::Rectangle<int> cell (int row, int step) const;
    /** The step of the song that plays, from 1; 0 while it stands still. */
    int playingStep() const                                 { return playing; }

private:
    static constexpr int numRows = (int) dsp::steps::numLanes, usualLength = 16, nameWidth = 58, gap = 4, margin = 6, ruler = 13;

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
    float penY = 0.0f, lastY = 0.0f;                        // where a drag draws, which with Shift moves slower than the mouse
    PictureLayer cells;                                     // all steps, without the one that plays
    float painted = 0;                                      // what a drag leaves behind in a row of switches

    Cell cellAt (juce::Point<int>) const;
    void setHovered (Cell);
    float valueAt (int row, float y) const;
    int numColumns() const;
    void apply (int row, const std::vector<float>&, const juce::String& label);
    void showMenu (int row);
    void drawCell (juce::Graphics&, int row, int step) const;
    void drawCells (juce::Graphics&) const;
    void drawAt (Cell from, Cell to);
    void drawValue (juce::Graphics&) const;
    void drawPlaying (juce::Graphics&) const;
};
}
