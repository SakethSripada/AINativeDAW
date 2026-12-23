#include "StepsCanvas.h"
#include "ui/controls/Knob.h"
#include "ui/review/MarkPainter.h"
#include "ui/theme/TrackColours.h"

namespace daw::ui
{
namespace
{
const juce::Colour evenBeat { 0xff42464b }, oddBeat { 0xff36393d };
constexpr int dotWidth = 26, knobWidth = 26;

juce::Rectangle<int> panArea (juce::Rectangle<int> row)         { return row.withLeft (StepsCanvas::headerWidth - 2 * knobWidth - 6).withWidth (knobWidth); }
juce::Rectangle<int> levelArea (juce::Rectangle<int> row)       { return row.withLeft (StepsCanvas::headerWidth - knobWidth - 4).withWidth (knobWidth); }
}

StepsCanvas::StepsCanvas (Workspace& w, StepLayout& l, int& scroll) : workspace (w), layout (l), scrollX (scroll)
{
    setOpaque (true);
    setTitle ("Steps");
    workspace.clock.add (*this);
}

StepsCanvas::~StepsCanvas()     { workspace.clock.remove (*this); }

bool StepsCanvas::canAdd() const
{
    const auto* p = pattern();
    const auto* owner = p != nullptr ? workspace.scene.track (p->owner) : nullptr;
    return owner != nullptr && owner->isGroup;
}

int StepsCanvas::idealHeight() const        { return ((int) rows.size() + (canAdd() ? 1 : 0)) * StepLayout::rowHeight; }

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

    repaint();
}

//==============================================================================
juce::Rectangle<int> StepsCanvas::cellAt (int row, int step) const
{
    return { headerWidth + layout.xOf (step) - scrollX, row * StepLayout::rowHeight + 4, layout.cellWidth, StepLayout::cellHeight };
}

juce::Rectangle<int> StepsCanvas::columnAt (int step) const
{
    return cellAt (0, step).withY (0).withHeight (getHeight());
}

StepsCanvas::Spot StepsCanvas::spotAt (juce::Point<int> p) const
{
    Spot spot { p.y >= 0 ? p.y / StepLayout::rowHeight : -1, Part::none, -1 };
    if (spot.row == (int) rows.size() && canAdd() && p.x < headerWidth) return { spot.row, Part::add, -1 };
    if (spot.row < 0 || spot.row >= (int) rows.size()) return {};
    const auto bounds = boundsOf (spot.row);

    if (p.x < 0)                                                                spot.part = Part::none;
    else if (p.x < dotWidth)                                                    spot.part = Part::mute;
    else if (panArea (bounds).contains (p))                                     spot.part = Part::pan;
    else if (levelArea (bounds).contains (p))                                   spot.part = Part::level;
    else if (p.x < headerWidth)                                                 spot.part = Part::name;
    else if ((spot.step = layout.indexAt (p.x - headerWidth + scrollX)) >= 0)   spot.part = Part::cell;
    return spot;
}

void StepsCanvas::frame (double)
{
    int now = -1;
    if (const auto* p = pattern(); p != nullptr && isShowing())
        if (const auto position = workspace.positionInPattern (p->number)) now = (int) (*position / layout.step);

    if (now == playingStep) return;
    if (playingStep >= 0) repaint (columnAt (playingStep));
    playingStep = now;
    if (playingStep >= 0) repaint (columnAt (playingStep));
}

//==============================================================================
void StepsCanvas::paint (juce::Graphics& g)
{
    const auto visible = g.getClipBounds();
    g.fillAll (colour::raised);

    for (int row = visible.getY() / StepLayout::rowHeight; row < (int) rows.size() && boundsOf (row).getY() < visible.getBottom(); ++row)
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

    // Below the rows the header column goes on, so that the split between them reads as one line.
    const int used = (int) rows.size() * StepLayout::rowHeight;
    g.setColour (colour::panel);
    g.fillRect (juce::Rectangle<int> (0, used, headerWidth, getHeight() - used));

    if (canAdd())
    {
        const auto row = boundsOf ((int) rows.size()).withWidth (headerWidth);
        g.setColour (hovered.part == Part::add ? colour::text : colour::text3);
        drawIcon (g, Icon::plus, row.withX (7).withWidth (12).toFloat(), 12.0f);
        drawText (g, "Add track", TextStyle::body, row.withTrimmedLeft (32));
    }

    if (playingStep >= 0 && ! rows.empty())
    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (headerWidth, 0, getWidth() - headerWidth, getHeight());
        const auto column = columnAt (playingStep).withHeight (used);
        g.setColour (colour::on.withAlpha (0.1f));
        g.fillRect (column);
        g.setColour (colour::select);
        g.fillRect (column.withHeight (2));
    }

    g.setColour (colour::ground);
    g.fillRect (headerWidth - 1, 0, 1, getHeight());
}

void StepsCanvas::paintHeader (juce::Graphics& g, int index)
{
    const auto* t = workspace.scene.track (rows[(std::size_t) index].track);
    if (t == nullptr) return;
    const auto row = boundsOf (index).withWidth (headerWidth);
    const bool isCurrent = t->number == workspace.selection.track();
    const bool isSilent = t->mute || t->isSilenced;
    const auto over = [&] (Part part) { return (edit == Edit::knob ? pressed : hovered) == Spot { index, part, -1 }; };

    g.setColour (isCurrent ? colour::row : colour::panel);
    g.fillRect (row);

    const auto dot = juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ 11.5f, (float) row.getCentreY() });
    g.setColour (over (Part::mute) ? colour::text : isSilent ? colour::text3 : colour::on);
    if (isSilent) g.drawEllipse (dot.reduced (0.6f), 1.2f); else g.fillEllipse (dot);

    g.setColour (t->colour);
    g.fillRect (22, row.getCentreY() - 10, 3, 20);
    g.setColour (isSilent ? colour::text3 : colour::text);
    drawText (g, t->name, isCurrent ? TextStyle::strong : TextStyle::body, row.withLeft (32).withRight (panArea (row).getX() - 4));

    const auto knobIn = [] (juce::Rectangle<int> area) { return area.withSizeKeepingCentre (22, 22).toFloat(); };
    drawKnob (g, knobIn (panArea (row)), panSpec.range.convertTo0to1 (t->pan), 0.5, colour::on, over (Part::pan));
    drawKnob (g, knobIn (levelArea (row)), levelSpec.range.convertTo0to1 (juce::jlimit (-100.0, 6.0, t->volume)), 0.0, colour::on, over (Part::level));
}

void StepsCanvas::paintCells (juce::Graphics& g, int index, juce::Rectangle<int> visible)
{
    const auto& row = rows[(std::size_t) index];
    const auto* t = workspace.scene.track (row.track);
    if (t == nullptr) return;
    const auto& colours = TrackColours::of (t->colour);
    const int first = juce::jmax (0, layout.indexAt (visible.getX() - headerWidth + scrollX));

    for (int i = first; i < (int) row.cells.size(); ++i)
    {
        const auto cell = cellAt (index, i).toFloat();
        if (cell.getX() >= (float) visible.getRight()) break;
        const auto& content = row.cells[(std::size_t) i];
        const bool isHovered = hovered.row == index && hovered.step == i;
        const auto off = layout.beatOf (i) % 2 == 0 ? evenBeat : oddBeat;

        if (content.count == 0)
        {
            g.setColour (isHovered ? off.brighter (0.12f) : off);
            g.fillRoundedRectangle (cell, size::radiusItem);
            continue;
        }

        const auto fill = content.mute ? colour::mutedClip : colours.base;
        g.setColour (content.mute ? off : colours.tint);
        g.fillRoundedRectangle (cell, size::radiusItem);
        const float height = cell.getHeight() * (0.25f + 0.75f * (float) content.velocity / 127.0f);
        g.setColour (isHovered ? colours.hover : fill);
        g.fillRoundedRectangle (cell.withTop (cell.getBottom() - height), size::radiusItem);

        g.setColour (colour::ink);
        for (int part = 1; part < content.count; ++part)
            g.fillRect (cell.getX() + cell.getWidth() * (float) part / (float) content.count - 0.75f, cell.getY(), 1.5f, cell.getHeight());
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
            g.setColour (m.type == Type::removed ? colour::text2 : colour::proposal);
            g.fillRect ((float) (headerWidth - scrollX + left), (float) boundsOf (index).getBottom() - 7.0f, juce::jmax (2.0f, (float) (right - left)), 2.0f);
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
            g.setColour (colour::proposalDim);
            g.fillRoundedRectangle (area, size::radiusItem);
            g.setColour (colour::proposal.withAlpha (0.55f));
            g.fillRect (area.withTop (area.getBottom() - area.getHeight() * (0.25f + 0.75f * (float) cell.velocity / 127.0f)).reduced (3.0f, 0.0f).withTrimmedBottom (3.0f));
        }
        if (type == Type::removed)
        {
            g.setColour (colour::raised.withAlpha (0.6f));
            g.fillRoundedRectangle (area, size::radiusItem);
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
        g.setColour (hovered.row == index && hovered.part == Part::cell ? evenBeat : layout.beatOf (i) % 2 == 0 ? oddBeat : colour::row);
        g.fillRoundedRectangle (cellAt (index, i).withRight (cellAt (index, last).getRight()).toFloat(), size::radiusItem);
    }

    const auto& list = p->notes.at (t->number);
    const auto [low, high] = std::minmax_element (list.begin(), list.end(), [] (auto& a, auto& b) { return a.pitch < b.pitch; });
    const float span = (float) juce::jmax (1, high->pitch - low->pitch), top = (float) boundsOf (index).getY() + 6.0f;
    const auto offset = (float) (headerWidth - scrollX);
    g.setColour (t->colour);

    for (auto& n : list)
    {
        if (n.start >= p->length) continue;
        const auto left = (float) layout.xOfTime (n.start), right = (float) layout.xOfTime (juce::jmin (p->length - 1, n.start + n.length - 1));
        g.fillRect (offset + left, top + 15.0f * (1.0f - (float) (n.pitch - low->pitch) / span), juce::jmax (2.0f, right - left), 3.0f);
    }
}
}
