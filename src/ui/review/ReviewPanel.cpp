#include "ReviewPanel.h"

namespace daw::ui
{
namespace
{
constexpr int lineHeight = 16, smallLineHeight = 14, headerHeight = 26, textLeft = 32;

/** Breaks a text into lines between words. What doesn't fit in the last one is cut when drawn. */
juce::StringArray wrapped (const juce::String& text, TextStyle style, int width, int maxLines)
{
    juce::StringArray lines;
    juce::String line;

    for (auto& word : juce::StringArray::fromTokens (text, " ", ""))
    {
        const auto longer = line.isEmpty() ? word : line + " " + word;
        if (line.isNotEmpty() && lines.size() + 1 < maxLines && textWidth (longer, style) > (float) width)
        {
            lines.add (line);
            line = word;
        }
        else line = longer;
    }

    if (line.isNotEmpty()) lines.add (line);
    return lines;
}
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
        Line line { y, 0, i, false, wrapped (row.title, TextStyle::body, textWidth, 2), wrapped (row.detail, TextStyle::small, textWidth, 3) };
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
            g.setColour (row.colour);
            g.fillRect (size::inset, area.getBottom() - 15, 8, 8);
            g.setColour (colour::text2);
            drawText (g, row.trackName, TextStyle::body, area.withTop (area.getBottom() - 20).withTrimmedLeft (size::inset + 14).withTrimmedRight (size::inset));
            continue;
        }

        if (line.row == current || line.row == hovered)
        {
            g.setColour (line.row == current ? colour::row : colour::raised);
            g.fillRect (area);
        }

        auto text = area.withTrimmedLeft (row.part ? textLeft : size::inset + 14).withTrimmedRight (size::inset).withTrimmedTop (6);
        if (row.part) drawCheckBox (g, juce::Rectangle<int> (size::inset, text.getY(), (int) checkBoxSize, lineHeight).toFloat(), row.isChosen, line.row == hovered, colour::proposal);

        g.setColour (row.isChosen ? colour::text : colour::text3);
        for (auto& part : line.title) drawText (g, part, TextStyle::body, text.removeFromTop (lineHeight));
        g.setColour (colour::text3);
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
void AgentStepList::update (int width)
{
    steps = review.agentSteps();
    setSize (width, (int) steps.size() * rowHeight);
    repaint();
}

juce::Rectangle<int> AgentStepList::undoArea (int index) const
{
    return { getWidth() - size::inset - 40, index * rowHeight + (rowHeight - 20) / 2, 40, 20 };
}

void AgentStepList::paint (juce::Graphics& g)
{
    for (int i = 0; i < (int) steps.size(); ++i)
    {
        const auto& step = steps[(std::size_t) i];
        const auto button = undoArea (i);
        auto text = juce::Rectangle<int> (size::inset, i * rowHeight + 4, button.getX() - size::inset - 8, rowHeight - 8);
        g.setColour (colour::text);
        drawText (g, step.label, TextStyle::body, text.removeFromTop (lineHeight));
        g.setColour (colour::text3);
        drawText (g, step.author + (step.detail.isEmpty() ? juce::String() : ": " + step.detail), TextStyle::small, text);

        g.setColour (hovered == i ? colour::controlHover : colour::control);
        g.fillRoundedRectangle (button.toFloat(), size::radiusControl);
        g.setColour (colour::text);
        drawText (g, "Undo", TextStyle::body, button, juce::Justification::centred);
    }
}

void AgentStepList::setHovered (int index)
{
    if (std::exchange (hovered, index) == index) return;
    juce::String text;
    if (index >= 0)
        if (const int later = steps[(std::size_t) index].laterSteps; later > 0)
            text = "Also takes back the " + (later == 1 ? juce::String ("change") : juce::String (later) + " changes") + " made after it";
    setTooltip (text);
    repaint();
}

void AgentStepList::mouseMove (const juce::MouseEvent& e)
{
    const int index = e.y / rowHeight;
    setHovered (index >= 0 && index < (int) steps.size() && undoArea (index).contains (e.getPosition()) ? index : -1);
}

void AgentStepList::mouseUp (const juce::MouseEvent& e)
{
    mouseMove (e);
    if (hovered >= 0 && e.mouseWasClicked()) review.undo (steps[(std::size_t) hovered]);
}

//==============================================================================
ReviewPanel::ReviewPanel (Review& r, FrameClock& c, std::function<void (Action)> perform)
    : review (r), clock (c), changeList (r), stepList (r),
      heard ("Listen to", { { Icon::none, "A  Original", "Hear the project as it is", shortcutText (Action::hearProposal) }, { Icon::none, "B  Proposed", "Hear it with the ticked changes", shortcutText (Action::hearProposal) } })
{
    setTitle ("Review");
    setOpaque (true);

    for (auto* child : std::initializer_list<juce::Component*> { &changeView, &stepView, &previous, &next, &close, &heard, &matchLoudness, &acceptButton, &rejectButton, &renewButton, &empty })
        addAndMakeVisible (child);

    changeView.setViewedComponent (&changeList, false);
    stepView.setViewedComponent (&stepList, false);
    for (auto* view : { &changeView, &stepView }) { view->setScrollBarsShown (true, false); view->setScrollBarThickness (8); }

    acceptButton.setOnColour (colour::proposal);
    acceptButton.setToggleState (true, juce::dontSendNotification);
    acceptButton.setTooltip ("Accept\t" + shortcutText (Action::acceptProposal));
    rejectButton.setTooltip ("Reject\t" + shortcutText (Action::rejectProposal));
    renewButton.setTooltip ("Tries the changes again on the project as it is now");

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

void ReviewPanel::reviewChanged()
{
    const auto* p = review.shown();
    const int count = review.chosenCount();
    const bool isOutOfDate = review.isOutOfDate(), hasProblem = review.problem().isNotEmpty();

    titleLines = p != nullptr ? wrapped (toJuce (p->label).isEmpty() ? juce::String ("Proposal") : toJuce (p->label), TextStyle::title, width - 2 * size::inset, 2) : juce::StringArray();
    for (auto* c : std::initializer_list<juce::Component*> { &changeView, &heard, &matchLoudness, &rejectButton }) c->setVisible (p != nullptr);
    for (auto* b : { &previous, &next }) b->setVisible (review.waiting() > 1);
    acceptButton.setVisible (p != nullptr && ! isOutOfDate && ! hasProblem);
    renewButton.setVisible (p != nullptr && (isOutOfDate || hasProblem));
    acceptButton.setLabel (review.rows().size() == 1 ? juce::String ("Accept") : "Accept " + juce::String (count) + (count == 1 ? " change" : " changes"));
    acceptButton.setEnabled (count > 0);
    heard.setSelected (review.isListeningToProposed() ? 1 : 0);
    heard.setEnabled (! hasProblem);
    matchLoudness.setToggleState (review.matchesLoudness(), juce::dontSendNotification);

    if (p == nullptr) empty.show ("No proposals are waiting"); else empty.setVisible (false);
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
    g.setColour (colour::text);
    drawText (g, "Review", TextStyle::strong, { size::inset, 0, 48, size::header });

    if (review.waiting() > 1)
    {
        g.setColour (colour::text3);
        drawText (g, juce::String (review.position() + 1) + " of " + juce::String (review.waiting()), TextStyle::body, { size::inset + 52, 0, 60, size::header });
    }

    g.setColour (colour::edge);
    g.fillRect (0, size::header - 1, getWidth(), 1);

    if (const auto* p = review.shown())
    {
        auto area = titleArea;
        g.setColour (colour::text);
        for (auto& line : titleLines) drawText (g, line, TextStyle::title, area.removeFromTop (18));
        g.setColour (review.problem().isNotEmpty() ? colour::mute : colour::text3);
        drawText (g, review.problem().isNotEmpty() ? "No longer works: " + review.problem() : "by " + toJuce (p->author), TextStyle::small, area);

        g.setColour (colour::text3);
        drawText (g, loudnessText, TextStyle::small, loudnessArea, juce::Justification::centredRight);
        g.setColour (colour::edge);
        g.fillRect (0, changeView.getY() - 1, getWidth(), 1);
        g.fillRect (0, changeView.getBottom(), getWidth(), 1);
    }

    if (! stepList.isEmpty())
    {
        g.setColour (colour::edge);
        g.fillRect (0, stepsHeader.getY(), getWidth(), 1);
        g.setColour (colour::text2);
        drawText (g, "Done by agents", TextStyle::body, stepsHeader.reduced (size::inset, 0));
    }
}

void ReviewPanel::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (size::header).withTrimmedBottom (1).withTrimmedRight (4);
    for (auto* b : { &close, &next, &previous }) b->setBounds (header.removeFromRight (24).withSizeKeepingCentre (24, size::controlHeight));

    // What agents did gets what the proposal leaves, but never less than a few rows.
    stepList.update (getWidth());
    const int smallestSteps = stepList.isEmpty() ? 0 : headerHeight + juce::jmin (stepList.getHeight(), 120);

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
        changeView.setBounds (area.removeFromTop (juce::jmin (changeList.getHeight() + 6, juce::jmax (60, area.getHeight() - buttons - smallestSteps))));
        auto bar = area.removeFromTop (buttons).reduced (size::inset, 10);
        rejectButton.setBounds (bar.removeFromRight (60));
        bar.removeFromRight (6);
        acceptButton.setBounds (bar);
        renewButton.setBounds (bar);
    }
    else
    {
        empty.setBounds (area.removeFromTop (juce::jmin (90, area.getHeight() - smallestSteps)));
    }

    stepsHeader = area.removeFromTop (headerHeight);
    stepView.setBounds (area);
}
}
