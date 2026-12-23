#pragma once

#include "ui/review/Review.h"

namespace daw::ui
{
/** Everything that was done to the project, newest first. A click on a step shows all of it and
    the script that made it; undo and redo reach any step that is still in the undo history. */
class HistoryList final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit HistoryList (Review& r) : review (r)       { setTitle ("History"); }

    void update (int width);
    void setOnlyAgents (bool);
    bool isEmpty() const                                { return steps.empty(); }

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    static constexpr int rowHeight = 40;

    Review& review;
    std::vector<Review::PastStep> steps;
    int hovered = -1, open = 0;                         // a row; the number of a step
    bool isOnlyAgents = false, isOverButton = false;
    juce::StringArray details, script;                  // of the open step

    int openRow() const;
    int openHeight() const;
    int top (int row) const;
    int rowAt (int y) const;                            // also for the details under it
    juce::Rectangle<int> buttonArea (int row) const;
    void setHovered (int row, bool isOverButton);
    void setOpen (int number);
};
}
