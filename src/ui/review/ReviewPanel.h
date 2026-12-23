#pragma once

#include "ui/controls/CheckBox.h"
#include "ui/controls/Choice.h"
#include "ui/controls/EmptyState.h"
#include "ui/review/HistoryList.h"
#include "ui/support/Actions.h"

namespace daw::ui
{
/** The changes of a proposal, by track, with a box to tick for each part. */
class ChangeList final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit ChangeList (Review& r) : review (r)    { setTitle ("Changes"); }

    void update (int width);
    void step (int by);                             // to the next or previous change

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { setHovered (-1); }
    void mouseUp (const juce::MouseEvent&) override;

    std::function<void (juce::Rectangle<int>)> onShow;      // a row that should be in view

private:
    struct Line
    {
        int y = 0, height = 0, row = 0;
        bool isHeader = false;
        juce::StringArray title, detail;
    };

    Review& review;
    std::vector<Line> lines;
    int hovered = -1, current = -1;                 // rows
    int proposal = 0;                               // that current is a row of

    const Line* lineAt (int y) const;
    void setHovered (int row);
    void choose (int row);
};

/** The side panel where the user decides about proposals and sees what was done, and by whom. */
class ReviewPanel final : public juce::Component, private Review::Listener, private FrameClock::Client
{
public:
    static constexpr int width = 268;

    ReviewPanel (Review&, FrameClock&, std::function<void (Action)> perform);
    ~ReviewPanel() override;

    enum class Page { proposals, history };
    void show (Page);
    Page page() const                           { return shownPage; }

    ChangeList& changes()                       { return changeList; }
    HistoryList& history()                      { return historyList; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override           { updateHistory(); }

private:
    Review& review;
    FrameClock& clock;

    ChangeList changeList;
    HistoryList historyList;
    juce::Viewport changeView, historyView;
    Page shownPage = Page::proposals;
    int lastWaiting = 0;
    Segmented pages, authors;
    Button previous { "Previous proposal", Icon::chevronLeft }, next { "Next proposal", Icon::chevronRight }, close { "Close", Icon::cross };
    Segmented heard;
    CheckBox matchLoudness { "Match loudness" };
    Button acceptButton { "Accept", Icon::none, "Accept", Button::Face::solid }, rejectButton { "Reject", Icon::none, "Reject", Button::Face::solid },
           renewButton { "Redo on current", Icon::none, "Redo on current", Button::Face::solid };
    EmptyState empty;

    juce::StringArray titleLines;
    juce::Rectangle<int> titleArea, loudnessArea;
    juce::String loudnessText;

    void updateHistory();

    void reviewChanged() override;
    void frame (double) override;
};
}
