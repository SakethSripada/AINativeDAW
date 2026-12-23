#include "ReviewPanel.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr int lineHeight = 16, smallLineHeight = 14, headerHeight = 26, textLeft = 32, plateInset = 4;
}

//==============================================================================
void ChangeList::update (int width)
{
    lines.clear();
    int y = 0;
    const auto& rows = review.rows();
    const int shown = review.shown() != nullptr ? review.shown()->number : 0;
    if (std::exchange (proposal, shown) != shown || current >= (int) rows.size()) current = -1;
    if (hovered >= (int) rows.size()) hovered = -1;

    for (int i = 0; i < (int) rows.size(); ++i)
    {
        const auto& row = rows[(std::size_t) i];

        if (i == 0 || row.track != rows[(std::size_t) i - 1].track)
        {
            lines.push_back ({ y, headerHeight, i, true, {}, {} });
            y += headerHeight;
        }

        const int textWidth = width - textLeft - size::inset;
        Line line { y, 0, i, false, wrapText (row.title, TextStyle::body, textWidth, 2), wrapText (row.detail, TextStyle::small, textWidth, 3) };
        line.height = 6 + line.title.size() * lineHeight + (line.detail.size() + (row.conflict.isNotEmpty() ? 1 : 0)) * smallLineHeight + 6;
        y += line.height;
        lines.push_back (std::move (line));
    }

    setSize (width, y);
    repaint();
}

void ChangeList::paint (juce::Graphics& g)
{
    for (auto& line : lines)
    {
        const auto& row = review.rows()[(std::size_t) line.row];
        auto area = juce::Rectangle<int> (0, line.y, getWidth(), line.height);

        if (line.isHeader)
        {
            fillRounded (g, juce::Rectangle<int> (size::inset, area.getBottom() - 15, 8, 8).toFloat(), row.colour, size::radiusNote);
            g.setColour (colour::text2);
            drawText (g, row.trackName, TextStyle::body, area.withTop (area.getBottom() - 20).withTrimmedLeft (size::inset + 14).withTrimmedRight (size::inset));
            continue;
        }

        const auto plate = area.reduced (plateInset, 0).toFloat();
        const bool isCurrent = line.row == current;
        if (isCurrent)                      drawRaised (g, plate, shade::row, size::radiusControl);
        else if (line.row == hovered)       fillRounded (g, plate, colour::raised, size::radiusControl);

        auto text = area.withTrimmedLeft (row.part ? textLeft : size::inset + 14).withTrimmedRight (size::inset).withTrimmedTop (6);
        if (row.part) drawCheckBox (g, juce::Rectangle<int> (size::inset, text.getY(), (int) checkBoxSize, lineHeight).toFloat(), row.isChosen, line.row == hovered, colour::proposal);

        const auto quiet = isCurrent ? colour::text2 : colour::text3;
        g.setColour (row.isChosen ? colour::text : quiet);
        for (auto& part : line.title) drawText (g, part, TextStyle::body, text.removeFromTop (lineHeight));
        g.setColour (quiet);
        for (auto& part : line.detail) drawText (g, part, TextStyle::small, text.removeFromTop (smallLineHeight));

        if (row.conflict.isNotEmpty())
        {
            g.setColour (colour::mute);
            drawText (g, "Out of date", TextStyle::small, text.removeFromTop (smallLineHeight));
        }
    }
}

const ChangeList::Line* ChangeList::lineAt (int y) const
{
    for (auto& line : lines) if (y >= line.y && y < line.y + line.height) return &line;
    return nullptr;
}

void ChangeList::setHovered (int row)
{
    if (std::exchange (hovered, row) == row) return;
    setTooltip (row >= 0 ? review.rows()[(std::size_t) row].conflict : juce::String());
    repaint();
}

void ChangeList::mouseMove (const juce::MouseEvent& e)
{
    const auto* line = lineAt (e.y);
    setHovered (line != nullptr && ! line->isHeader ? line->row : -1);
}

void ChangeList::mouseUp (const juce::MouseEvent& e)
{
    const auto* line = lineAt (e.y);
    if (line == nullptr || line->isHeader || ! e.mouseWasClicked()) return;
    const auto row = review.rows()[(std::size_t) line->row];
    if (row.part && e.x < textLeft - 2) return review.setChosen (*row.part, ! row.isChosen);
    choose (line->row);
}

void ChangeList::choose (int index)
{
    current = index;
    repaint();
    for (auto& line : lines) if (line.row == index && ! line.isHeader && onShow) onShow ({ 0, line.y, getWidth(), line.height });
    review.go (review.rows()[(std::size_t) index]);
}

void ChangeList::step (int by)
{
    const int count = (int) review.rows().size();
    if (count > 0) choose (current < 0 ? (by > 0 ? 0 : count - 1) : (current + by + count) % count);
}

//==============================================================================
ReviewPanel::ReviewPanel (Review& r, FrameClock& c, std::function<void (Action)> perform)
    : review (r), clock (c), changeList (r), historyList (r),
      pages ("Review", { { Icon::none, "Proposals", "What agents propose" }, { Icon::none, "History", "What was done, and by whom", shortcutText (Action::showHistory) } }),
      authors ("Whose changes", { { Icon::none, "Everyone", "All changes" }, { Icon::none, "Agents", "Only what agents did" } }),
      heard ("Listen to", { { Icon::none, "A  Original", "Hear the project as it is", shortcutText (Action::hearProposal) }, { Icon::none, "B  Proposed", "Hear it with the ticked changes", shortcutText (Action::hearProposal) } })
{
    setTitle ("Review");
    setOpaque (true);

    for (auto* child : std::initializer_list<juce::Component*> { &changeView, &historyView, &pages, &authors, &previous, &next, &close, &heard, &matchLoudness, &acceptButton, &rejectButton, &renewButton, &empty })
        addAndMakeVisible (child);

    changeView.setViewedComponent (&changeList, false);
    historyView.setViewedComponent (&historyList, false);
    for (auto* view : { &changeView, &historyView }) { view->setScrollBarsShown (true, false); view->setScrollBarThickness (8); }

    acceptButton.setOnColour (colour::proposal);
    acceptButton.setToggleState (true, juce::dontSendNotification);
    acceptButton.setTooltip ("Accept\t" + shortcutText (Action::acceptProposal));
    rejectButton.setTooltip ("Reject\t" + shortcutText (Action::rejectProposal));
    renewButton.setTooltip ("Tries the changes again on the project as it is now");

    pages.setQuiet (true);
    pages.onChange = [this] (int i) { show (i == 0 ? Page::proposals : Page::history); };
    authors.onChange = [this] (int i) { historyList.setOnlyAgents (i == 1); resized(); repaint(); };
    previous.onClick = [this] { review.showNext (-1); };
    next.onClick = [this] { review.showNext (1); };
    close.onClick = [perform] { perform (Action::showReview); };
    acceptButton.onClick = [perform] { perform (Action::acceptProposal); };
    rejectButton.onClick = [perform] { perform (Action::rejectProposal); };
    renewButton.onClick = [this] { review.renew(); };
    heard.onChange = [this] (int i) { review.listenToProposed (i == 1); };
    matchLoudness.onClick = [this] { review.setMatchesLoudness (matchLoudness.getToggleState()); };

    changeList.onShow = [this] (juce::Rectangle<int> row)
    {
        const auto shown = changeView.getViewArea();
        if (row.getY() < shown.getY()) changeView.setViewPosition (0, row.getY());
        if (row.getBottom() > shown.getBottom()) changeView.setViewPosition (0, row.getBottom() - shown.getHeight());
    };

    review.addListener (this);
    clock.add (*this);
    reviewChanged();
}

ReviewPanel::~ReviewPanel()
{
    clock.remove (*this);
    review.removeListener (this);
}

void ReviewPanel::show (Page page)
{
    shownPage = page;
    reviewChanged();
}

/** The list can be long, so it is only kept up to date while it shows. */
void ReviewPanel::updateHistory()
{
    if (! isVisible() || shownPage != Page::history) return;
    historyList.update (getWidth());
}

void ReviewPanel::reviewChanged()
{
    // A new proposal asks for a decision, so it comes to the front.
    const int waiting = review.waiting();
    if (waiting > std::exchange (lastWaiting, waiting)) shownPage = Page::proposals;
    const bool isHistory = shownPage == Page::history;
    pages.setSelected (isHistory ? 1 : 0);
    for (auto* c : std::initializer_list<juce::Component*> { &historyView, &authors }) c->setVisible (isHistory);

    const auto* p = isHistory ? nullptr : review.shown();
    const int count = review.chosenCount();
    const bool isOutOfDate = review.isOutOfDate(), hasProblem = review.problem().isNotEmpty();

    titleLines = p != nullptr ? wrapText (toJuce (p->label).isEmpty() ? juce::String ("Proposal") : toJuce (p->label), TextStyle::title, width - 2 * size::inset, 2) : juce::StringArray();
    for (auto* c : std::initializer_list<juce::Component*> { &changeView, &heard, &matchLoudness, &rejectButton }) c->setVisible (p != nullptr);
    for (auto* b : { &previous, &next }) b->setVisible (! isHistory && waiting > 1);
    acceptButton.setVisible (p != nullptr && ! isOutOfDate && ! hasProblem);
    renewButton.setVisible (p != nullptr && (isOutOfDate || hasProblem));
    acceptButton.setLabel (review.rows().size() == 1 ? juce::String ("Accept") : "Accept " + juce::String (count) + (count == 1 ? " change" : " changes"));
    acceptButton.setEnabled (count > 0);
    heard.setSelected (review.isListeningToProposed() ? 1 : 0);
    heard.setEnabled (! hasProblem);
    matchLoudness.setToggleState (review.matchesLoudness(), juce::dontSendNotification);

    updateHistory();
    if (isHistory && historyList.isEmpty()) empty.show ("Nothing has been done yet");
    else if (! isHistory && p == nullptr)   empty.show ("No proposals are waiting");
    else                                    empty.setVisible (false);
    resized();
    repaint();
}

void ReviewPanel::frame (double)
{
    const auto difference = review.loudnessDifference();
    const auto text = ! difference ? juce::String() : (*difference > 0 ? "+" : "") + decibelText (*difference) + " LU";
    if (std::exchange (loudnessText, text) != text) repaint (loudnessArea);
}

void ReviewPanel::paint (juce::Graphics& g)
{
    g.fillAll (colour::panel);
    const bool isHistory = shownPage == Page::history;

    if (! isHistory && review.waiting() > 1)
    {
        g.setColour (colour::text3);
        drawText (g, juce::String (review.position() + 1) + "/" + juce::String (review.waiting()), TextStyle::small, { previous.getX() - 28, 0, 26, size::header }, juce::Justification::centredRight);
    }

    if (const auto* p = isHistory ? nullptr : review.shown())
    {
        auto area = titleArea;
        g.setColour (colour::text);
        for (auto& line : titleLines) drawText (g, line, TextStyle::title, area.removeFromTop (18));
        g.setColour (review.problem().isNotEmpty() ? colour::mute : colour::text3);
        drawText (g, review.problem().isNotEmpty() ? "No longer works: " + review.problem() : "by " + toJuce (p->author), TextStyle::small, area);

        g.setColour (colour::text3);
        drawText (g, loudnessText, TextStyle::small, loudnessArea, juce::Justification::centredRight);

        // Space is enough until the list goes on behind its edges.
        if (changeList.getHeight() <= changeView.getHeight()) return;
        drawGroove (g, getLocalBounds().withBottom (changeView.getY()));
        drawGroove (g, getLocalBounds().withBottom (changeView.getBottom() + 1));
    }
}

void ReviewPanel::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (size::header).withTrimmedRight (4);
    for (auto* b : { &close, &next, &previous }) b->setBounds (header.removeFromRight (24).withSizeKeepingCentre (24, size::controlHeight));

    pages.setBounds (header.withTrimmedLeft (size::inset).withSizeKeepingCentre (header.getWidth() - size::inset, size::controlHeight).withWidth (pages.idealWidth()));

    if (shownPage == Page::history)
    {
        authors.setBounds (area.removeFromTop (size::toolbar).withTrimmedLeft (size::inset).withSizeKeepingCentre (area.getWidth() - size::inset, size::controlHeight).withWidth (authors.idealWidth()));
        empty.setBounds (area.withHeight (juce::jmin (90, area.getHeight())));
        historyView.setBounds (area);
        updateHistory();
        return;
    }

    if (review.shown() != nullptr)
    {
        area.removeFromTop (8);
        titleArea = area.removeFromTop (titleLines.size() * 18 + 16).reduced (size::inset, 0);
        area.removeFromTop (8);
        heard.setBounds (area.removeFromTop (size::controlHeight).withTrimmedLeft (size::inset).withWidth (heard.idealWidth()));
        area.removeFromTop (6);
        loudnessArea = area.removeFromTop (18).reduced (size::inset, 0);
        matchLoudness.setBounds (loudnessArea.withWidth (matchLoudness.idealWidth()));
        loudnessArea = loudnessArea.withTrimmedLeft (matchLoudness.getWidth() + 8);
        area.removeFromTop (9);

        changeList.update (getWidth());
        constexpr int buttons = 46;
        changeView.setBounds (area.removeFromTop (juce::jmin (changeList.getHeight() + 6, juce::jmax (60, area.getHeight() - buttons))));
        auto bar = area.removeFromTop (buttons).reduced (size::inset, 10);
        rejectButton.setBounds (bar.removeFromRight (60));
        bar.removeFromRight (6);
        acceptButton.setBounds (bar);
        renewButton.setBounds (bar);
    }
    else
    {
        empty.setBounds (area.withHeight (juce::jmin (90, area.getHeight())));
    }
}
}
