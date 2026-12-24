#include "HistoryView.h"

namespace daw::ui
{
HistoryView::HistoryView (Review& r)
    : review (r), list (r), authors ("Whose changes", { { Icon::none, "Everyone", "All changes" }, { Icon::none, "Agents", "Only what agents did" } })
{
    setTitle ("History");
    setOpaque (true);
    addAndMakeVisible (view);
    addAndMakeVisible (authors);
    addChildComponent (empty);
    view.setViewedComponent (&list, false);
    view.setScrollBarsShown (true, false);
    view.setScrollBarThickness (8);
    authors.onChange = [this] (int i) { list.setOnlyAgents (i == 1); update(); };
    review.addListener (this);
}

HistoryView::~HistoryView()     { review.removeListener (this); }

/** The list can be long, so it is only kept up to date while it shows. */
void HistoryView::update()
{
    if (! isVisible()) return;
    list.update (getWidth());
    if (list.isEmpty()) empty.show ("Nothing has been done yet"); else empty.setVisible (false);
}

void HistoryView::resized()
{
    auto area = getLocalBounds();
    const auto top = area.removeFromTop (size::toolbar).withTrimmedLeft (size::inset);
    authors.setBounds (top.withSizeKeepingCentre (top.getWidth(), size::controlHeight).withWidth (juce::jmin (top.getWidth(), authors.idealWidth())));
    empty.setBounds (area.withHeight (juce::jmin (90, area.getHeight())));
    view.setBounds (area);
    update();
}
}
