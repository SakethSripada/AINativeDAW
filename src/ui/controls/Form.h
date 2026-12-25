#pragma once

#include "ui/theme/Text.h"

namespace daw::ui
{
/** Rows of settings: a label, a control, and under it a note where the choice needs one. */
class Form : public juce::Component
{
public:
    static constexpr int labelWidth = 120, rowGap = 10, noteHeight = 18;

    /** Returns the row's index, for its note. A width of 0 fills the row. */
    int addRow (const juce::String& label, juce::Component& control, int width = 0, int height = size::controlHeight)
    {
        rows.push_back ({ label, {}, &control, width, height });
        control.setTitle (label);
        addAndMakeVisible (control);
        return (int) rows.size() - 1;
    }

    /** Several lines are separated by line breaks. The form keeps its height for a changed note
        only if the number of lines stays the same. */
    void setNote (int row, const juce::String& text)
    {
        if (std::exchange (rows[(std::size_t) row].note, text) == text) return;
        resized();
        repaint();
    }

    /** Rows that have nothing to choose now leave no gap. */
    void setShown (int row, bool isShown)
    {
        rows[(std::size_t) row].control->setVisible (isShown);
        resized();
        repaint();
    }

    void setHeight (int row, int height)
    {
        if (std::exchange (rows[(std::size_t) row].height, height) != height) resized();
    }

    int idealHeight() const
    {
        int height = -rowGap;
        for (auto& row : rows) if (row.isShown()) height += row.totalHeight() + rowGap;
        return height;
    }

    void paint (juce::Graphics& g) override
    {
        for (int y = 0; auto& row : rows)
        {
            if (! row.isShown()) continue;
            g.setColour (color::text2);
            drawText (g, row.label, TextStyle::body, { 0, y, labelWidth - size::inset, juce::jmin (row.height, size::controlHeight) });

            g.setColour (color::text3);
            for (auto area = getLocalBounds().withTop (y + row.height + 2).withLeft (labelWidth); auto& line : row.noteLines())
                drawText (g, line, TextStyle::small, area.removeFromTop (noteHeight));

            y += row.totalHeight() + rowGap;
        }
    }

    void resized() override
    {
        for (int y = 0; auto& row : rows)
        {
            if (! row.isShown()) continue;
            row.control->setBounds (labelWidth, y, row.width > 0 ? row.width : getWidth() - labelWidth, row.height);
            y += row.totalHeight() + rowGap;
        }
    }

private:
    struct Row
    {
        juce::String label, note;
        juce::Component* control;
        int width, height;

        bool isShown() const                    { return control->isVisible(); }
        juce::StringArray noteLines() const     { return note.isEmpty() ? juce::StringArray() : juce::StringArray::fromLines (note); }
        int totalHeight() const                 { return height + (note.isEmpty() ? 0 : 2 + noteHeight * noteLines().size()); }
    };

    std::vector<Row> rows;
};
}
