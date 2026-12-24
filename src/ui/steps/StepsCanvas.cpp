#include "StepsCanvas.h"
#include "commands/TrackSound.h"
#include "library/Catalog.h"
#include "notation/Pitch.h"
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

StepsCanvas::StepsCanvas (Workspace& w, const ShownNotes& s, StepLayout& l, TimeAxis& a, double& top)
    : shape (l), timeline (*this, a, top, 1.0, 1.0e6, shape), workspace (w), shown (s), layout (l), axis (a), scrollY (top)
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
        for (int track : p->channels) addRows (*p, track);

    const auto colorOf = [this] (const Row& row) { const auto* t = workspace.scene.track (row.track); return t != nullptr ? t->color : juce::Colour(); };
    hasSeveralColors = std::adjacent_find (rows.begin(), rows.end(), [&] (auto& a, auto& b) { return colorOf (a) != colorOf (b); }) != rows.end();
    repaint();
}

const std::map<int, std::string>& StepsCanvas::drumsOf (int number)
{
    static const std::map<int, std::string> none;
    const auto* t = workspace.session.project().track (number);
    const auto sound = t != nullptr ? commands::soundOf (workspace.session.project(), *t) : std::nullopt;
    if (! sound || sound->id.empty()) return none;

    // Reading them opens the files of the kit, so once is enough.
    auto found = kits.find (sound->id);
    if (found == kits.end()) found = kits.emplace (sound->id, library::Catalog::get().keyNames (sound->id)).first;
    return found->second;
}

void StepsCanvas::addRows (const PatternItem& p, int track)
{
    const auto lane = p.notes.find (track);
    const auto list = lane != p.notes.end() ? lane->second : NoteList();
    const auto& drums = drumsOf (track);

    if (drums.empty())
    {
        const auto* t = workspace.scene.track (track);
        rows.push_back ({ track, {}, t != nullptr ? t->name : juce::String(), steps::isMelodic (list), steps::cells (list, layout.step, p.length) });
        return;
    }

    // Notes that the kit has no drum for keep a row, or they couldn't be seen.
    auto names = drums;
    for (auto& n : list) names.try_emplace (n.pitch, notation::printPitch (n.pitch));
    for (auto& [pitch, name] : names) rows.push_back ({ track, pitch, toJuce (name), false, steps::cells (steps::atPitch (list, pitch), layout.step, p.length) });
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
    const bool isDrumOfKit = rows[(std::size_t) spot.row].pitch.has_value();            // its levels are those of the kit

    if (p.x < 0)                                                                spot.part = Part::none;
    else if (p.x < dotWidth && ! isDrumOfKit)                                   spot.part = Part::mute;
    else if (panArea (bounds).contains (p) && ! isDrumOfKit)                    spot.part = Part::pan;
    else if (levelArea (bounds).contains (p) && ! isDrumOfKit)                  spot.part = Part::level;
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
    g.fillAll (color::grouped);
    g.setColour (color::panel);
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
        if (isOver) fillRounded (g, row.reduced (3, 2).toFloat(), color::control, size::radiusControl);
        g.setColour (isOver ? color::text : color::text3);
        drawIcon (g, Icon::plus, row.withX (6).withWidth (12).toFloat(), 12.0f);
        drawText (g, "Add a drum", TextStyle::body, row.withTrimmedLeft (nameX));
    }

    // Below the squares, where nothing is covered.
    for (auto topic : { Hints::Topic::nothingToHear, Hints::Topic::placeHits })
        if (workspace.hints.shows (topic))
        {
            g.setColour (color::text2);
            drawText (g, Hints::textOf (topic), TextStyle::body, boundsOf ((int) rows.size()).withTrimmedLeft (headerWidth + 8));
        }

    if (playingStep >= 0 && ! rows.empty())
    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (headerWidth, 0, getWidth() - headerWidth, getHeight());
        fillRounded (g, columnAt (playingStep).withY (boundsOf (0).getY()).withHeight ((int) rows.size() * StepLayout::rowHeight).expanded (1, -1).toFloat(), color::on.withAlpha (0.1f), size::radiusControl);
    }
}

void StepsCanvas::paintHeader (juce::Graphics& g, int index)
{
    const auto& shownRow = rows[(std::size_t) index];
    const auto* t = workspace.scene.track (shownRow.track);
    if (t == nullptr) return;
    const auto row = boundsOf (index).withWidth (headerWidth);
    const bool isCurrent = ! shownRow.pitch && t->number == workspace.selection.track();
    const bool isSilent = t->mute || t->isSilenced;
    const auto over = [&] (Part part) { return (edit == Edit::knob ? pressed : hovered) == Spot { index, part, -1 }; };

    if (isCurrent) drawRaised (g, row.reduced (3, 1).toFloat(), shade::row, size::radiusControl);

    // The steps already show the color, unless there are several to tell apart.
    const auto faint = isCurrent ? color::text2 : color::text3;
    const auto center = row.getCentre().withX (12).toFloat();
    const auto dot = over (Part::mute) ? color::text : isSilent ? faint : hasSeveralColors ? t->color : color::on;
    g.setColour (dot);
    if (isSilent) g.drawEllipse (juce::Rectangle<float> (5.8f, 5.8f).withCentre (center), 1.2f); else drawDot (g, center, 7.0f, dot);

    g.setColour (isSilent ? faint : color::text);
    drawText (g, shownRow.name, isCurrent ? TextStyle::strong : TextStyle::body, row.withLeft (nameX).withRight (panArea (row).getX() - 4));
    if (shownRow.pitch) return;

    const auto knobIn = [] (juce::Rectangle<int> area) { return area.withSizeKeepingCentre (22, 22).toFloat(); };
    drawKnob (g, knobIn (panArea (row)), panSpec.range.convertTo0to1 (t->pan), 0.5, color::on, over (Part::pan));
    drawKnob (g, knobIn (levelArea (row)), levelSpec.range.convertTo0to1 (juce::jlimit (-100.0, 6.0, t->volume)), 0.0, color::on, over (Part::level));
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
        drawStep (g, cell, { t->color, velocity, content.count, layout.beatOf (i) % 2 == 0, isHovered, content.mute });
    }
}

/** What a proposal would do to the steps of a row. */
void StepsCanvas::paintMarks (juce::Graphics& g, int index)
{
    using Type = Marks::Type;
    const auto& row = rows[(std::size_t) index];
    const auto* marks = workspace.marks().notesIn (shown.pattern(), workspace.selection);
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
                      m.type == Type::removed ? color::text2 : color::proposal);
        }
        return;
    }

    // Several notes in one step are a roll, which is one thing to look at.
    struct Cell { bool isAdded = false, isRemoved = false, isChosen = true; int velocity = 0; };
    std::map<int, Cell> cells;

    for (auto& m : lane->second)
    {
        if (row.pitch && m.shown().pitch != *row.pitch) continue;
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
            fillRounded (g, area, color::proposalDim, size::radiusItem);
            g.setColour (color::proposal.withAlpha (0.55f));
            g.fillRect (area.withTop (area.getBottom() - area.getHeight() * (0.25f + 0.75f * (float) cell.velocity / 127.0f)).reduced (3.0f, 0.0f).withTrimmedBottom (3.0f));
        }
        if (type == Type::removed)
        {
            fillRounded (g, area, color::grouped.withAlpha (0.6f), size::radiusItem);
            drawHatching (g, area, color::text2.withAlpha (0.4f));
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
        drawPill (g, { offset + left, std::round (top + 14.0f * (1.0f - (float) (n.pitch - low->pitch) / span)), juce::jmax (2.0f, right - left), 4.0f }, t->color);
    }
}
}
