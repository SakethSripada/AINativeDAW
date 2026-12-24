#include "StepsCanvas.h"
#include "ui/controls/Knob.h"
#include "ui/review/MarkPainter.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr int dotWidth = 26, knobWidth = 26, nameX = 30;

juce::Rectangle<int> panArea (juce::Rectangle<int> row)         { return row.withLeft (StepsCanvas::headerWidth - 2 * knobWidth - 6).withWidth (knobWidth); }
juce::Rectangle<int> levelArea (juce::Rectangle<int> row)       { return row.withLeft (StepsCanvas::headerWidth - knobWidth - 4).withWidth (knobWidth); }
}

StepsCanvas::StepsCanvas (Workspace& w, StepLayout& l, TimeAxis& a, double& top)
    : shape (l), timeline (*this, a, top, 1.0, 1.0e6, shape), workspace (w), layout (l), axis (a), scrollY (top)
{
    setOpaque (true);
    setTitle ("Steps");
    timeline.left = headerWidth;
    workspace.hints.addListener (this);
}

bool StepsCanvas::canAdd() const
{
    const auto* p = pattern();
    const auto* owner = p != nullptr ? workspace.scene.track (p->owner) : nullptr;
    return owner != nullptr && owner->isGroup;
}

int StepsCanvas::idealHeight() const        { return ((int) rows.size() + (canAdd() || workspace.hints.shows (Hints::Topic::placeHits) || workspace.hints.shows (Hints::Topic::nothingToHear) ? 1 : 0)) * StepLayout::rowHeight; }

void StepsCanvas::rebuild()
{
    rows.clear();

    if (const auto* p = pattern())
        for (int track : p->channels)
        {
            const auto lane = p->notes.find (track);
            Row row { track, false, {} };
            static const NoteList none;
            const auto& laneNotes = lane != p->notes.end() ? lane->second : none;
            row.isMelodic = steps::isMelodic (laneNotes);
            row.cells = steps::cells (laneNotes, layout.step, p->length);
            rows.push_back (std::move (row));
        }

    const auto colourOf = [this] (const Row& row) { const auto* t = workspace.scene.track (row.track); return t != nullptr ? t->colour : juce::Colour(); };
    hasSeveralColours = std::adjacent_find (rows.begin(), rows.end(), [&] (auto& a, auto& b) { return colourOf (a) != colourOf (b); }) != rows.end();
    repaint();
}

//==============================================================================
juce::Rectangle<int> StepsCanvas::cellAt (int row, int step) const
{
    return { headerWidth + layout.xOf (step) - scrollX(), boundsOf (row).getY() + 4, layout.cellWidth, StepLayout::cellHeight };
}

juce::Rectangle<int> StepsCanvas::columnAt (int step) const
{
    return cellAt (0, step).withY (0).withHeight (getHeight());
}

StepsCanvas::Spot StepsCanvas::spotAt (juce::Point<int> p) const
{
    const int y = p.y + juce::roundToInt (scrollY);
    Spot spot { y >= 0 ? y / StepLayout::rowHeight : -1, Part::none, -1 };
    if (spot.row == (int) rows.size() && canAdd() && p.x < headerWidth) return { spot.row, Part::add, -1 };
    if (spot.row < 0 || spot.row >= (int) rows.size()) return {};
    const auto bounds = boundsOf (spot.row);

    if (p.x < 0)                                                                spot.part = Part::none;
    else if (p.x < dotWidth)                                                    spot.part = Part::mute;
    else if (panArea (bounds).contains (p))                                     spot.part = Part::pan;
    else if (levelArea (bounds).contains (p))                                   spot.part = Part::level;
    else if (p.x < headerWidth)                                                 spot.part = Part::name;
    else if ((spot.step = layout.indexAt (p.x - headerWidth + scrollX())) >= 0)   spot.part = Part::cell;
    return spot;
}

void StepsCanvas::frame (double seconds)
{
    const auto* p = pattern();
    const auto position = p != nullptr && isShowing() ? workspace.positionInPattern (p->number) : std::nullopt;
    timeline.follow (position ? std::optional (layout.xOfTime (*position) - scrollX()) : std::nullopt, workspace.transport.isPlaying());
    timeline.frame (seconds);

    const int now = position ? (int) (*position / layout.step) : -1;
    if (now == playingStep) return;
    if (playingStep >= 0) repaint (columnAt (playingStep).expanded (1, 0));
    playingStep = now;
    if (playingStep >= 0) repaint (columnAt (playingStep).expanded (1, 0));
}

//==============================================================================
void StepsCanvas::paint (juce::Graphics& g)
{
    const auto visible = g.getClipBounds();
    g.fillAll (colour::grouped);
    g.setColour (colour::panel);
    g.fillRect (getLocalBounds().withWidth (headerWidth));

    for (int row = juce::jmax (0, (visible.getY() + juce::roundToInt (scrollY)) / StepLayout::rowHeight); row < (int) rows.size() && boundsOf (row).getY() < visible.getBottom(); ++row)
    {
        if (visible.getRight() > headerWidth)
        {
            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (headerWidth, 0, getWidth() - headerWidth, getHeight());
            if (rows[(std::size_t) row].isMelodic) paintMelody (g, row); else paintCells (g, row, visible);
            paintMarks (g, row);
        }

        if (visible.getX() < headerWidth) paintHeader (g, row);
    }

    if (canAdd())
    {
        const auto row = boundsOf ((int) rows.size()).withWidth (headerWidth);
        const bool isOver = hovered.part == Part::add;
        if (isOver) fillRounded (g, row.reduced (3, 2).toFloat(), colour::control, size::radiusControl);
        g.setColour (isOver ? colour::text : colour::text3);
        drawIcon (g, Icon::plus, row.withX (6).withWidth (12).toFloat(), 12.0f);
        drawText (g, "Add track", TextStyle::body, row.withTrimmedLeft (nameX));
    }

    // Below the squares, where nothing is covered.
    for (auto topic : { Hints::Topic::nothingToHear, Hints::Topic::placeHits })
        if (workspace.hints.shows (topic))
        {
            g.setColour (colour::text2);
            drawText (g, Hints::textOf (topic), TextStyle::body, boundsOf ((int) rows.size()).withTrimmedLeft (headerWidth + 8));
        }

    if (playingStep >= 0 && ! rows.empty())
    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (headerWidth, 0, getWidth() - headerWidth, getHeight());
        fillRounded (g, columnAt (playingStep).withY (boundsOf (0).getY()).withHeight ((int) rows.size() * StepLayout::rowHeight).expanded (1, -1).toFloat(), colour::on.withAlpha (0.1f), size::radiusControl);
    }
}

void StepsCanvas::paintHeader (juce::Graphics& g, int index)
{
    const auto* t = workspace.scene.track (rows[(std::size_t) index].track);
    if (t == nullptr) return;
    const auto row = boundsOf (index).withWidth (headerWidth);
    const bool isCurrent = t->number == workspace.selection.track();
    const bool isSilent = t->mute || t->isSilenced;
    const auto over = [&] (Part part) { return (edit == Edit::knob ? pressed : hovered) == Spot { index, part, -1 }; };

    if (isCurrent) drawRaised (g, row.reduced (3, 1).toFloat(), shade::row, size::radiusControl);

    // The steps already show the colour, unless there are several to tell apart.
    const auto faint = isCurrent ? colour::text2 : colour::text3;
    const auto centre = row.getCentre().withX (12).toFloat();
    const auto dot = over (Part::mute) ? colour::text : isSilent ? faint : hasSeveralColours ? t->colour : colour::on;
    g.setColour (dot);
    if (isSilent) g.drawEllipse (juce::Rectangle<float> (5.8f, 5.8f).withCentre (centre), 1.2f); else drawDot (g, centre, 7.0f, dot);

    g.setColour (isSilent ? faint : colour::text);
    drawText (g, t->name, isCurrent ? TextStyle::strong : TextStyle::body, row.withLeft (nameX).withRight (panArea (row).getX() - 4));

    const auto knobIn = [] (juce::Rectangle<int> area) { return area.withSizeKeepingCentre (22, 22).toFloat(); };
    drawKnob (g, knobIn (panArea (row)), panSpec.range.convertTo0to1 (t->pan), 0.5, colour::on, over (Part::pan));
    drawKnob (g, knobIn (levelArea (row)), levelSpec.range.convertTo0to1 (juce::jlimit (-100.0, 6.0, t->volume)), 0.0, colour::on, over (Part::level));
}

void StepsCanvas::paintCells (juce::Graphics& g, int index, juce::Rectangle<int> visible)
{
    const auto& row = rows[(std::size_t) index];
    const auto* t = workspace.scene.track (row.track);
    if (t == nullptr) return;
    const int first = juce::jmax (0, layout.indexAt (visible.getX() - headerWidth + scrollX()));

    for (int i = first; i < (int) row.cells.size(); ++i)
    {
        const auto cell = cellAt (index, i).toFloat();
        if (cell.getX() >= (float) visible.getRight()) break;
        const auto& content = row.cells[(std::size_t) i];
        const bool isHovered = hovered.row == index && hovered.step == i;
        const int velocity = content.count > 0 ? juce::jmax (1, content.velocity) : 0;
        drawStep (g, cell, { t->colour, velocity, content.count, layout.beatOf (i) % 2 == 0, isHovered, content.mute });
    }
}

/** What a proposal would do to the steps of a row. */
void StepsCanvas::paintMarks (juce::Graphics& g, int index)
{
    using Type = Marks::Type;
    const auto& row = rows[(std::size_t) index];
    const auto* marks = workspace.marks().notesIn (workspace.selection.pattern(), workspace.selection);
    if (marks == nullptr) return;
    const auto lane = marks->find (row.track);
    if (lane == marks->end()) return;

    if (row.isMelodic)
    {
        // A melody is drawn too small here to mark each note.
        for (auto& m : lane->second)
        {
            const auto left = layout.xOfTime (m.shown().start), right = layout.xOfTime (m.shown().start + m.shown().length - 1);
            drawPill (g, { (float) (headerWidth - scrollX() + left), (float) boundsOf (index).getBottom() - 7.0f, juce::jmax (2.0f, (float) (right - left)), 2.0f },
                      m.type == Type::removed ? colour::text2 : colour::proposal);
        }
        return;
    }

    // Several notes in one step are a roll, which is one thing to look at.
    struct Cell { bool isAdded = false, isRemoved = false, isChosen = true; int velocity = 0; };
    std::map<int, Cell> cells;

    for (auto& m : lane->second)
    {
        auto& cell = cells[steps::indexOf (m.shown().start, layout.step)];
        (m.type == Type::removed ? cell.isRemoved : cell.isAdded) = true;
        cell.isChosen = cell.isChosen && m.isChosen;
        cell.velocity = juce::jmax (cell.velocity, m.shown().velocity);
    }

    for (auto& [step, cell] : cells)
    {
        if (step < 0 || step >= (int) row.cells.size()) continue;
        const auto area = cellAt (index, step).toFloat();
        const bool isNew = row.cells[(std::size_t) step].count == 0;

        // Added means that the step was empty; anything else done to a full step changes it.
        const auto type = isNew ? Type::added : cell.isRemoved && ! cell.isAdded ? Type::removed : Type::changed;

        if (type == Type::added)
        {
            fillRounded (g, area, colour::proposalDim, size::radiusItem);
            g.setColour (colour::proposal.withAlpha (0.55f));
            g.fillRect (area.withTop (area.getBottom() - area.getHeight() * (0.25f + 0.75f * (float) cell.velocity / 127.0f)).reduced (3.0f, 0.0f).withTrimmedBottom (3.0f));
        }
        if (type == Type::removed)
        {
            fillRounded (g, area, colour::grouped.withAlpha (0.6f), size::radiusItem);
            drawHatching (g, area, colour::text2.withAlpha (0.4f));
        }

        drawMarkOutline (g, area, type, cell.isChosen, size::radiusItem);
        if (area.getWidth() > markTabSize + 3.0f) drawMarkTab (g, area, type);
    }
}

void StepsCanvas::paintMelody (juce::Graphics& g, int index)
{
    const auto* p = pattern();
    const auto* t = workspace.scene.track (rows[(std::size_t) index].track);
    if (p == nullptr || t == nullptr) return;

    for (int i = 0; i < layout.count(); i += (int) juce::jmax<Ticks> (1, notation::ticksPerBeat / layout.step))
    {
        const int last = juce::jmin (layout.count() - 1, i + (int) juce::jmax<Ticks> (1, notation::ticksPerBeat / layout.step) - 1);
        const auto face = hovered.row == index && hovered.part == Part::cell ? shade::stepEven.bottom : layout.beatOf (i) % 2 == 0 ? shade::stepOdd.top : shade::stepOdd.bottom;
        fillRounded (g, cellAt (index, i).withRight (cellAt (index, last).getRight()).toFloat(), face, size::radiusItem);
    }

    const auto& list = p->notes.at (t->number);
    const auto [low, high] = std::minmax_element (list.begin(), list.end(), [] (auto& a, auto& b) { return a.pitch < b.pitch; });
    const float span = (float) juce::jmax (1, high->pitch - low->pitch), top = (float) boundsOf (index).getY() + 6.0f;
    const auto offset = (float) (headerWidth - scrollX());

    for (auto& n : list)
    {
        if (n.start >= p->length) continue;
        const auto left = (float) layout.xOfTime (n.start), right = (float) layout.xOfTime (juce::jmin (p->length - 1, n.start + n.length - 1));
        drawPill (g, { offset + left, std::round (top + 14.0f * (1.0f - (float) (n.pitch - low->pitch) / span)), juce::jmax (2.0f, right - left), 4.0f }, t->colour);
    }
}
}
