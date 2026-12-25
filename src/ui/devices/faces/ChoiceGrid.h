#pragma once

#include "ui/devices/ParameterControls.h"

namespace daw::ui
{
/** All choices of a setting as cells in rows, for one that has too many for a single row and that gives a device its
    character. Each row may have a word before it. */
class ChoiceGrid final : public ParameterControl, public HintSource
{
public:
    /** The glyph is a path on a grid of 24 units. A cell that stands for several choices is lit for the others as well. */
    struct Cell { int choice = 0; juce::String label; const char* glyph = nullptr; std::vector<int> others {}; };
    struct Row { juce::String heading; std::vector<Cell> cells; };

    ChoiceGrid (ShownDevice&, std::string_view id, std::vector<Row>);

    static constexpr int rowHeight = 22, rowGap = 3;
    static int heightFor (int numRows)              { return numRows * (rowHeight + rowGap) - rowGap; }
    /** For cells with a picture above the word. */
    void setRowHeight (int h)                       { height = h; repaint(); }
    void setHeadingWidth (int w)                    { headingWidth = w; repaint(); }

    void refresh() override;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override     { repaint(); }
    void focusLost (FocusChangeType) override       { repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    juce::Rectangle<int> areaOf (int choice) const;

private:
    const std::vector<Row> rows;
    int height = rowHeight, headingWidth = 0, shown = 0, hovered = -1;

    juce::Rectangle<int> areaOf (std::size_t row, std::size_t cell) const;
    int choiceAt (juce::Point<int>) const;          // -1 for none
    static bool holds (const Cell& c, int choice)   { return c.choice == choice || std::ranges::find (c.others, choice) != c.others.end(); }
};
}
