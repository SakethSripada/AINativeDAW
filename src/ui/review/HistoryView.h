#pragma once

#include "ui/controls/Choice.h"
#include "ui/controls/EmptyState.h"
#include "ui/review/HistoryList.h"
#include "ui/support/Pane.h"

namespace daw::ui
{
/** What was done to the project, and by whom. */
class HistoryView final : public Pane, private Review::Listener
{
public:
    explicit HistoryView (Review&);
    ~HistoryView() override;

    HistoryList& steps()                        { return list; }

    void paint (juce::Graphics& g) override     { g.fillAll (color::panel); }
    void resized() override;
    void visibilityChanged() override           { update(); }

private:
    Review& review;
    HistoryList list;
    juce::Viewport view;
    Segmented authors;
    EmptyState empty;

    void update();
    void reviewChanged() override               { update(); }
};
}
