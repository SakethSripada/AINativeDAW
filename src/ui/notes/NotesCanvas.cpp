#include "NotesCanvas.h"
#include "ui/notes/NoteDrags.h"
#include "ui/review/MarkPainter.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"
#include "ui/theme/Text.h"
#include "ui/theme/TrackColours.h"

namespace daw::ui
{
NotesCanvas::NotesCanvas (Workspace& w, NotesState& s) : workspace (w), state (s)
{
    setOpaque (true);
    setTitle ("Note grid");
    workspace.clock.add (*this);
}

NotesCanvas::~NotesCanvas()     { workspace.clock.remove (*this); }

const NoteList& NotesCanvas::notes() const
{
    static const NoteList none;
    const auto* p = pattern();
    if (p == nullptr) return none;
    const auto lane = p->notes.find (state.channel);
    return lane != p->notes.end() ? lane->second : none;
}

//==============================================================================
juce::Rectangle<float> NotesCanvas::areaOf (const Note& n) const
{
    const auto left = (float) state.axis.toX (n.start), right = (float) state.axis.toX (n.start + n.length);
    return juce::Rectangle<float>::leftTopRightBottom (left + 0.5f, (float) (state.rows.yOf (n.pitch) - state.scrollY) + 0.5f,
                                                       juce::jmax (left + 3.0f, right - 0.5f), (float) (state.rows.yOf (n.pitch) - state.scrollY + state.rows.height) - 0.5f);
}

void NotesCanvas::paintGrid (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    static const juce::Colour outside { 0xff191a1b }, inside { 0xff212325 }, root { 0xff2a2c2f };
    const auto& pitches = state.rows.pitches();
    const int first = juce::jmax (0, (visible.getY() + state.scrollY) / state.rows.height);

    for (int row = first; row < (int) pitches.size(); ++row)
    {
        const int y = row * state.rows.height - state.scrollY;
        if (y >= visible.getBottom()) break;
        const int pitch = pitches[(std::size_t) row];

        // Without a key the grid follows the keyboard.
        const bool isInside = state.key ? state.key->contains (pitch) : ! juce::MidiMessage::isMidiNoteBlack (pitch);
        const bool isRoot = state.key && pitch % 12 == state.key->root;
        g.setColour (isRoot ? root : isInside ? inside : outside);
        g.fillRect (visible.getX(), y, visible.getWidth(), state.rows.height);
        g.setColour (colour::deep);
        g.fillRect (visible.getX(), y + state.rows.height - 1, visible.getWidth(), 1);
    }

    const auto bar = workspace.scene.bar();
    const auto step = visibleGrid (state.grid, state.axis, bar);

    for (Ticks t = snap::down (state.axis.toTicks (visible.getX() - 1), step); ; t += step)
    {
        const int x = juce::roundToInt (state.axis.toX (t));
        if (x > visible.getRight()) break;
        g.setColour (t % bar == 0 ? colour::outline : t % notation::ticksPerBeat == 0 ? colour::line : juce::Colours::black.withAlpha (0.28f));
        g.fillRect (x, visible.getY(), 1, visible.getHeight());
    }

    if (const auto* p = pattern())
    {
        const int end = juce::roundToInt (state.axis.toX (p->length));
        g.setColour (colour::ground.withAlpha (0.55f));
        g.fillRect (visible.withLeft (juce::jmax (visible.getX(), end)));
        g.setColour (colour::textOff);
        g.fillRect (end, visible.getY(), 1, visible.getHeight());
    }
}

void NotesCanvas::paintGhosts (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    const auto* p = pattern();
    if (p == nullptr || ! state.showsGhosts) return;

    for (auto& [channel, lane] : p->notes)
    {
        const auto* t = workspace.scene.track (channel);
        if (channel == state.channel || t == nullptr) continue;
        g.setColour (t->colour.withAlpha (0.55f));

        for (auto& n : lane)
            if (const auto area = areaOf (n); state.rows.isShown (n.pitch) && area.toNearestInt().intersects (visible))
                g.drawRoundedRectangle (area.reduced (0.6f), 1.5f, 1.25f);
    }
}

void NotesCanvas::paintNotes (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    const auto* t = workspace.scene.track (state.channel);
    if (t == nullptr) return;
    const auto& colours = TrackColours::of (t->colour);
    const auto clip = visible.toFloat();

    for (auto& n : notes())
    {
        if (! state.rows.isShown (n.pitch)) continue;
        const auto area = areaOf (n);
        if (! area.intersects (clip)) continue;
        const NoteKey key { state.channel, n.start, n.pitch };
        const bool isSelected = workspace.selection.hasNote (key);

        g.setColour (isSelected ? colours.selected : n.mute ? colour::mutedClip : hovered == key ? colours.hover : colours.forVelocity (n.velocity));
        g.fillRoundedRectangle (area, 1.5f);

        if (isSelected)
        {
            g.setColour (colour::select);
            g.drawRoundedRectangle (area.reduced (0.75f), 1.5f, 1.5f);
        }

        if (area.getWidth() >= 30.0f && area.getHeight() >= 10.0f)
        {
            // The name stays in view while a long note scrolls past the edge.
            g.setColour (colour::ink);
            auto name = area.toNearestInt().reduced (4, 0);
            name.setLeft (juce::jlimit (name.getX(), juce::jmax (name.getX(), name.getRight() - 24), 4));
            drawText (g, pitchName (n.pitch, state.key), TextStyle::smallStrong, name);
        }
    }
}

/** What a proposal would do to the notes of the lane. */
void NotesCanvas::paintMarks (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    using Type = Marks::Type;
    const auto* marks = workspace.marks().notesIn (workspace.selection.pattern(), workspace.selection);
    if (marks == nullptr) return;
    const auto lane = marks->find (state.channel);
    if (lane == marks->end()) return;

    for (auto& m : lane->second)
    {
        const auto& n = m.shown();
        if (! state.rows.isShown (n.pitch)) continue;
        const auto area = areaOf (n);
        if (! area.getUnion (areaOf (m.type == Type::changed ? m.before : n)).intersects (visible.toFloat())) continue;

        if (m.type == Type::added)
        {
            g.setColour (colour::proposalDim);
            g.fillRoundedRectangle (area, 1.5f);
            drawHatching (g, area, colour::proposal.withAlpha (0.35f));
        }

        if (m.type == Type::removed)
        {
            g.setColour (colour::canvas.withAlpha (0.6f));
            g.fillRoundedRectangle (area, 1.5f);
            drawHatching (g, area, colour::text2.withAlpha (0.35f));
        }

        drawMarkOutline (g, area, m.type, m.isChosen, 1.5f);
        // At the end, as the name of the pitch is at the start.
        if (area.getWidth() >= 2.5f * markTabSize) drawMarkTab (g, area.withLeft (area.getRight() - markTabSize), m.type);

        // Loudness is only a shade of the fill, too little to compare by eye.
        if (m.type == Type::changed && m.before.velocity != n.velocity && area.getWidth() >= 80.0f)
        {
            g.setColour (colour::ink);
            drawText (g, juce::String (m.before.velocity) + " to " + juce::String (n.velocity), TextStyle::small, area.toNearestInt().withTrimmedLeft (18).withTrimmedRight (14), juce::Justification::centredRight);
        }
    }
}

void NotesCanvas::paint (juce::Graphics& g)
{
    const auto visible = g.getClipBounds();
    g.fillAll (colour::canvas);
    paintGrid (g, visible);
    paintGhosts (g, visible);
    paintNotes (g, visible);
    paintMarks (g, visible);

    if (notes().empty() && pattern() != nullptr)
    {
        g.setColour (colour::text2);
        drawText (g, "Click to add a note", TextStyle::body, getLocalBounds(), juce::Justification::centred);
    }

    if (! marquee.isEmpty())
    {
        g.setColour (colour::select.withAlpha (0.08f));
        g.fillRect (marquee);
        g.setColour (colour::select.withAlpha (0.8f));
        g.drawRect (marquee, 1);
    }

    if (playheadX >= 0)
    {
        g.setColour (colour::select);
        g.fillRect ((float) playheadX, 0.0f, 1.5f, (float) getHeight());
    }
}

void NotesCanvas::frame (double)
{
    int x = -1;
    if (const auto* p = pattern(); p != nullptr && isShowing())
        if (const auto position = workspace.positionInPattern (p->number)) x = juce::roundToInt (state.axis.toX (*position));
    if (x == playheadX) return;
    repaint (playheadX - 1, 0, 4, getHeight());
    playheadX = x;
    repaint (playheadX - 1, 0, 4, getHeight());
}

void NotesCanvas::setMarquee (juce::Rectangle<int> area)
{
    repaint (marquee.expanded (2));
    marquee = area;
    repaint (marquee.expanded (2));
}

//==============================================================================
NotesCanvas::Hit NotesCanvas::hitTest (juce::Point<float> p) const
{
    const auto time = timeAt (p.x);
    const int pitch = pitchAt (p.y);
    const auto& list = notes();

    // The last one is drawn on top.
    for (auto n = list.rbegin(); n != list.rend(); ++n)
    {
        if (n->pitch != pitch || time < n->start) continue;
        const double left = state.axis.toX (n->start), right = juce::jmax (left + 3.0, state.axis.toX (n->start + n->length));
        if (p.x >= right) continue;
        const double edge = juce::jmin (6.0, (right - left) / 4.0);
        return { &*n, p.x < left + edge ? Zone::start : p.x >= right - edge ? Zone::end : Zone::body };
    }

    return {};
}

std::vector<NoteKey> NotesCanvas::notesIn (Ticks start, Ticks end, int lowest, int highest) const
{
    std::vector<NoteKey> found;
    for (auto& n : notes())
        if (n.start < end && n.start + n.length > start && n.pitch >= lowest && n.pitch <= highest) found.push_back ({ state.channel, n.start, n.pitch });
    return found;
}

std::unique_ptr<CanvasDrag> NotesCanvas::beginDrag (const juce::MouseEvent& e)
{
    if (e.mods.isMiddleButtonDown())    return makeNotePanDrag (*this);
    if (e.mods.isPopupMenu())           return makeNoteEraseDrag (*this);
    const auto hit = hitTest (e.position);
    const auto tool = workspace.tool();

    if (! hit)
    {
        if (tool == Tool::draw && ! e.mods.isCommandDown()) return makeNoteDrawDrag (*this, e);
        return makeNoteMarqueeDrag (*this, e, tool == Tool::pointer && ! e.mods.isAnyModifierKeyDown());
    }

    const auto note = *hit.note;
    const NoteKey key { state.channel, note.start, note.pitch };
    if (e.mods.isCommandDown())         { workspace.selection.toggleNote (key); return nullptr; }
    if (tool == Tool::slice)            return makeNoteSliceDrag (*this, note);
    if (tool == Tool::mute)             return makeNoteMuteDrag (*this, ! note.mute);
    if (! workspace.selection.hasNote (key)) workspace.selection.setNotes ({ key });
    if (hit.zone == Zone::body || e.mods.isShiftDown()) return makeNoteMoveDrag (*this, note, e);
    return makeNoteResizeDrag (*this, note, hit.zone == Zone::end);
}

void NotesCanvas::mouseDown (const juce::MouseEvent& e)
{
    if (drag != nullptr || pattern() == nullptr) return;
    drag = beginDrag (e);
    if (drag == nullptr) return;
    drag->move (e);
    setMouseCursor (drag->cursor());
    beginDragAutoRepeat (30);
}

void NotesCanvas::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == nullptr) return;

    if (isRealDrag (e) && ! e.mods.isMiddleButtonDown())
    {
        const auto beyond = [] (int at, int length) { return at < 0 ? at : at > length ? at - length : 0; };
        const int dx = beyond (e.x, getWidth()), dy = beyond (e.y, getHeight());

        if (dx != 0 || dy != 0)
        {
            state.axis.scrollBy (juce::jlimit (-16, 16, dx / 2));
            state.scrollY += juce::jlimit (-16, 16, dy / 2);
            if (onViewMoved) onViewMoved();
        }
    }

    drag->move (e);
}

void NotesCanvas::mouseUp (const juce::MouseEvent& e)
{
    if (auto finished = std::move (drag)) finished->finish();
    mouseMove (e);
}

bool NotesCanvas::cancelDrag()
{
    if (drag == nullptr) return false;
    drag.reset();
    setMouseCursor (juce::MouseCursor::NormalCursor);
    return true;
}

void NotesCanvas::mouseMove (const juce::MouseEvent& e)
{
    const auto hit = hitTest (e.position);
    const auto tool = workspace.tool();
    const auto now = hit ? std::optional<NoteKey> ({ state.channel, hit.note->start, hit.note->pitch }) : std::nullopt;

    if (now != hovered)
    {
        hovered = now;
        repaint();
    }

    setMouseCursor (hit && tool != Tool::slice && tool != Tool::mute && hit.zone != Zone::body ? juce::MouseCursor::LeftRightResizeCursor
                    : hit && tool == Tool::slice ? juce::MouseCursor::IBeamCursor
                    : ! hit && tool == Tool::draw ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor);
}

void NotesCanvas::mouseExit (const juce::MouseEvent&)
{
    if (drag == nullptr && std::exchange (hovered, std::nullopt)) repaint();
}

void NotesCanvas::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const double direction = wheel.isReversed ? -1.0 : 1.0, dx = wheel.deltaX * direction, dy = wheel.deltaY * direction;

    if (e.mods.isCommandDown() && e.mods.isShiftDown())
    {
        const double at = (double) (e.y + state.scrollY) / state.rows.height;
        state.rows.height = juce::jlimit (PitchRows::smallest, PitchRows::largest, state.rows.height + ((dy != 0.0 ? dy : dx) > 0 ? 1 : -1));
        state.scrollY = juce::roundToInt (at * state.rows.height) - e.y;
    }
    else if (e.mods.isCommandDown())    state.axis.zoomAround (e.position.x, std::pow (1.8, dy != 0.0 ? dy : dx), NotesState::finest, NotesState::coarsest);
    else if (e.mods.isShiftDown())      state.axis.scrollBy (-(dy != 0.0 ? dy : dx) * 240.0);
    else
    {
        state.scrollY -= juce::roundToInt (dy * 200.0);
        state.axis.scrollBy (-dx * 240.0);
    }

    if (onViewMoved) onViewMoved();
}

//==============================================================================
Hint NotesCanvas::hintAt (juce::Point<int> p, juce::ModifierKeys mods)
{
    if (drag != nullptr) return { drag->describe(), { { "Alt", "Ignore grid" }, { "Esc", "Cancel" } } };
    const auto hit = hitTest (p.toFloat());
    const auto tool = workspace.tool();

    if (! hit)
    {
        const auto place = pitchName (pitchAt ((float) p.y), state.key) + ", " + barText (workspace.scene, juce::jmax<Ticks> (0, timeAt ((float) p.x)));
        if (mods.isCommandDown())   return { place, { { "Drag", "Select" }, { "Wheel", "Zoom" } } };
        if (tool == Tool::draw)     return { place, { { "Click", "Add note" }, { "Drag", "Set length" }, { "Right drag", "Delete" } } };
        return { place, { { "Click", workspace.selection.notes().empty() ? "Add note" : "Select none" }, { "Drag", "Select" }, { "Ctrl wheel", "Zoom" }, { "Middle drag", "Pan" } } };
    }

    const auto subject = pitchName (hit.note->pitch, state.key) + ", velocity " + juce::String (hit.note->velocity) + ", " + lengthText (workspace.scene, hit.note->length);
    if (tool == Tool::slice)        return { subject, { { "Click", "Cut" }, { "Alt", "Ignore grid" } } };
    if (tool == Tool::mute)         return { subject, { { "Click", hit.note->mute ? "Unmute" : "Mute" } } };
    if (mods.isShiftDown())         return { subject, { { "Drag", "Copy" } } };
    if (mods.isAltDown())           return { subject, { { "Drag up or down", "Velocity" }, { "Drag sideways", "Ignore grid" } } };
    if (hit.zone != Zone::body)     return { subject, { { "Drag", "Length" }, { "Alt drag", "Ignore grid" } } };
    return { subject, { { "Drag", "Move" }, { "Drag edge", "Length" }, { "Alt drag", "Velocity" }, { "Shift drag", "Copy" }, { "Right click", "Delete" } } };
}
}
