#include "NotesCanvas.h"
#include "ui/notes/NoteDrags.h"
#include "ui/review/MarkPainter.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"
#include "ui/theme/TrackColors.h"

namespace daw::ui
{
NotesCanvas::NotesCanvas (Workspace& w, NotesState& s) : workspace (w), state (s), timeline (*this, s.axis, s.scrollY, NotesState::finest, NotesState::coarsest)
{
    setOpaque (true);
    setTitle ("Note grid");
    addChildComponent (tip);
    timeline.keepPicture();
    workspace.hints.addListener (this);
}

const NoteList& NotesCanvas::notes() const
{
    static const NoteList none;
    const auto* p = pattern();
    if (p == nullptr) return none;
    const auto lane = p->notes.find (state.channel);
    return lane != p->notes.end() ? lane->second : none;
}

//==============================================================================
/** Beside the grid line and as high as its row; the lowest pixel is the shade of the note. */
juce::Rectangle<float> NotesCanvas::areaOf (const Note& n) const
{
    const int left = state.axis.pixelAt (n.start) + 1, right = state.axis.pixelAt (n.start + n.length);
    return juce::Rectangle<int> (left, state.rows.yOf (n.pitch) - state.top(), juce::jmax (3, right - left), state.rows.height).toFloat();
}

void NotesCanvas::paintGrid (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    const auto& pitches = state.rows.pitches();
    const PixelGrid grid (g);
    const auto line = [&] (int y, juce::Colour c)
    {
        g.setColour (c);
        g.fillRect (grid.across ((float) visible.getX(), (float) y - grid.line(), (float) visible.getWidth()));
    };

    // Without a key the grid follows the keyboard.
    const auto toneOf = [&] (int pitch)
    {
        const bool isInside = state.key ? state.key->contains (pitch) : ! juce::MidiMessage::isMidiNoteBlack (pitch);
        return state.key && pitch % 12 == state.key->root ? color::panel : isInside ? color::recess : color::canvas;
    };
    const int first = juce::jmax (0, (visible.getY() + state.top()) / state.rows.height);

    for (int row = first; row < (int) pitches.size(); ++row)
    {
        const int y = row * state.rows.height - state.top();
        if (y >= visible.getBottom()) break;
        const int pitch = pitches[(std::size_t) row];

        const int bottom = y + state.rows.height;
        g.setColour (toneOf (pitch));
        g.fillRect (visible.getX(), y, visible.getWidth(), state.rows.height);

        // Tone tells rows apart. Lines are for where white keys meet, and for the rows of a folded
        // grid, which all have the same tone.
        if (pitch % 12 == 0 || pitch % 12 == 5)     line (bottom, color::deep);
        else if (state.isFolded && state.key)       line (bottom, color::canvas);
    }

    const auto bar = workspace.scene.barIn (workspace.selection.pattern());
    const auto step = visibleGrid (state.step (bar), state.axis, bar);

    for (Ticks t = snap::down (state.axis.toTicks (visible.getX() - 1), step); ; t += step)
    {
        const int x = state.axis.pixelAt (t);
        if (x > visible.getRight()) break;
        g.setColour (t % bar == 0 ? color::outline : t % notation::ticksPerBeat == 0 ? color::lineSection : color::lineGuide);
        g.fillRect (grid.down ((float) x, (float) visible.getY(), (float) visible.getHeight()));
    }

    if (const auto* p = pattern())
    {
        const int end = state.axis.pixelAt (p->length);
        g.setColour (color::ground.withAlpha (0.55f));
        g.fillRect (visible.withLeft (juce::jmax (visible.getX(), end)));
        g.setColour (color::textOff);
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
        g.setColour (t->color.withAlpha (0.55f));

        for (auto& n : lane)
            if (const auto area = areaOf (n); state.rows.isShown (n.pitch) && area.toNearestInt().intersects (visible))
            {
                const auto outline = area.withTrimmedBottom (1.0f).reduced (0.6f);
                g.drawRoundedRectangle (outline, cornerRadius (outline.getWidth(), outline.getHeight(), size::radiusNote), 1.25f);
            }
    }
}

void NotesCanvas::paintNotes (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    const auto* t = workspace.scene.track (state.channel);
    if (t == nullptr) return;
    const auto& colors = TrackColors::of (t->color);
    const auto clip = visible.toFloat();

    for (auto& n : notes())
    {
        if (! state.rows.isShown (n.pitch)) continue;
        const auto area = areaOf (n);
        // A few dragged notes are far apart, and most notes between them stay as they are.
        if (! area.intersects (clip) || ! g.clipRegionIntersects (area.getSmallestIntegerContainer().expanded (2))) continue;
        const auto key = keyOf (n);
        const bool isSelected = workspace.selection.hasNote (key);

        drawNote (g, area, isSelected ? colors.selected : n.mute ? color::mutedClip : hovered == key ? colors.hover : colors.forVelocity (n.velocity), isSelected);

        if (area.getWidth() >= 30.0f && area.getHeight() >= 10.0f)
        {
            // The name stays in view while a long note scrolls past the edge.
            g.setColour (n.mute && ! isSelected ? color::mutedName : color::ink);
            auto name = area.toNearestInt().withTrimmedBottom (1).reduced (5, 0);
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
        const auto area = areaOf (n).withTrimmedBottom (1.0f);
        const auto radius = cornerRadius (area.getWidth(), area.getHeight(), size::radiusNote);
        if (! area.getUnion (areaOf (m.type == Type::changed ? m.before : n)).intersects (visible.toFloat())) continue;

        if (m.type == Type::added)
        {
            fillRounded (g, area, color::proposalDim, radius);
            drawHatching (g, area, color::proposal.withAlpha (0.35f));
        }

        if (m.type == Type::removed)
        {
            fillRounded (g, area, color::canvas.withAlpha (0.6f), radius);
            drawHatching (g, area, color::text2.withAlpha (0.35f));
        }

        drawMarkOutline (g, area, m.type, m.isChosen, radius);
        // At the end, as the name of the pitch is at the start.
        if (area.getWidth() >= 2.5f * markTabSize) drawMarkTab (g, area.withLeft (area.getRight() - markTabSize), m.type);

        // Loudness is only a shade of the fill, too little to compare by eye.
        if (m.type == Type::changed && m.before.velocity != n.velocity && area.getWidth() >= 80.0f)
        {
            g.setColour (color::ink);
            drawText (g, juce::String (m.before.velocity) + " to " + juce::String (n.velocity), TextStyle::small, area.toNearestInt().withTrimmedLeft (18).withTrimmedRight (14), juce::Justification::centredRight);
        }
    }
}

void NotesCanvas::paint (juce::Graphics& g)
{
    const auto visible = g.getClipBounds();
    g.fillAll (color::canvas);
    paintGrid (g, visible);
    paintGhosts (g, visible);
    paintNotes (g, visible);
    paintMarks (g, visible);

    if (workspace.hints.shows (Hints::Topic::addNote))
    {
        g.setColour (color::text2);
        drawText (g, Hints::textOf (Hints::Topic::addNote), TextStyle::body, getLocalBounds(), juce::Justification::centred);
    }

    if (! marquee.isEmpty())
    {
        fillRounded (g, marquee.toFloat(), color::select.withAlpha (0.08f), size::radiusNote);
        drawSolidRing (g, marquee.toFloat(), size::radiusNote, color::select.withAlpha (0.8f));
    }

    if (playheadX >= 0)
    {
        g.setColour (color::select);
        g.fillRect ((float) playheadX, 0.0f, 1.5f, (float) getHeight());
    }
}

int NotesCanvas::frame (double seconds)
{
    const auto playheadAt = [this]
    {
        const auto* p = pattern();
        const auto position = p != nullptr && isShowing() ? workspace.positionInPattern (p->number) : std::nullopt;
        return position ? std::optional ((double) state.axis.toX (*position)) : std::nullopt;
    };

    timeline.follow (playheadAt(), workspace.transport.isPlaying());
    timeline.frame (seconds);

    const auto place = playheadAt();
    const int x = place ? juce::roundToInt (*place) : -1;
    if (x == playheadX) return x;
    repaint (playheadX - 1, 0, 4, getHeight());
    playheadX = x;
    repaint (playheadX - 1, 0, 4, getHeight());
    return x;
}

void NotesCanvas::viewMoved()
{
    const auto moved = timeline.movePicture();
    if (! moved) return;
    if (playheadX >= 0) playheadX += moved->x;

    // The name of a note that begins before the view stays at the edge.
    if (moved->x != 0) repaint (0, 0, 48 + std::abs (moved->x), getHeight());
}

juce::Range<int> NotesCanvas::notesChanged()
{
    const auto* p = pattern();
    Drawn now;

    if (p != nullptr)
    {
        now = { p->number, state.channel, p->length, {}, p->notes };
        now.others.erase (state.channel);
        for (auto& n : notes()) now.notes.push_back ({ n, workspace.selection.hasNote (keyOf (n)) });
    }

    const auto before = std::exchange (drawn, std::move (now));

    if (before.pattern != drawn.pattern || before.channel != drawn.channel || before.length != drawn.length || before.others != drawn.others || before.notes.empty() != drawn.notes.empty())
    {
        repaint();
        return { 0, getWidth() };
    }

    const auto order = [] (auto& a, auto& b)
    {
        const auto of = [] (auto& n) { return std::tuple (n.first.start, n.first.pitch, n.first.length, n.first.velocity, n.first.mute, n.second); };
        return of (a) < of (b);
    };
    std::vector<std::pair<Note, bool>> changed;
    std::set_symmetric_difference (before.notes.begin(), before.notes.end(), drawn.notes.begin(), drawn.notes.end(), std::back_inserter (changed), order);

    juce::Range<int> width;
    for (auto& [n, isSelected] : changed)
    {
        const auto area = areaOf (n).getSmallestIntegerContainer().expanded (2);
        if (state.rows.isShown (n.pitch)) repaint (area);
        width = width.isEmpty() ? area.getHorizontalRange() : width.getUnionWith (area.getHorizontalRange());
    }
    return width;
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
        if (n.start < end && n.start + n.length > start && n.pitch >= lowest && n.pitch <= highest) found.push_back (keyOf (n));
    return found;
}

std::unique_ptr<CanvasDrag> NotesCanvas::beginDrag (const juce::MouseEvent& e)
{
    if (e.mods.isMiddleButtonDown())    return timeline.makePanDrag (e);
    if (e.mods.isPopupMenu())           return makeNoteEraseDrag (*this);
    const auto hit = hitTest (e.position);
    const auto tool = workspace.tool();

    if (! hit)
    {
        if (tool == Tool::draw && ! e.mods.isCommandDown()) return makeNoteDrawDrag (*this, e);
        return makeNoteMarqueeDrag (*this, e, tool == Tool::pointer && ! e.mods.isAnyModifierKeyDown());
    }

    const auto note = *hit.note;
    const auto key = keyOf (note);
    if (e.mods.isCommandDown())         { workspace.selection.toggleNote (key); return nullptr; }
    if (tool == Tool::slice)            return makeNoteSliceDrag (*this, note);
    if (tool == Tool::mute)             return makeNoteMuteDrag (*this, ! note.mute);
    if (! workspace.selection.hasNote (key)) workspace.selection.setNotes ({ key });
    if (hit.zone == Zone::body || e.mods.isShiftDown()) return makeNoteMoveDrag (*this, note, e);
    return makeNoteResizeDrag (*this, note, hit.zone == Zone::end, e);
}

void NotesCanvas::mouseDown (const juce::MouseEvent& e)
{
    if (timeline.current() != nullptr || pattern() == nullptr) return;
    timeline.press (beginDrag (e), e);
    if (const auto* drag = timeline.current()) setMouseCursor (drag->cursor());
}

void NotesCanvas::mouseDrag (const juce::MouseEvent& e)      { timeline.drag (e); }

void NotesCanvas::mouseUp (const juce::MouseEvent& e)
{
    timeline.release (e);
    if (const auto hit = hitTest (e.position); hit && ! e.mods.isPopupMenu() && ! isRealDrag (e) && workspace.tool() == Tool::pointer)
        workspace.hints.noteClicked (keyOf (*hit.note));
    mouseMove (e);
}

bool NotesCanvas::cancelDrag()
{
    if (! timeline.cancel()) return false;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    return true;
}

void NotesCanvas::hintChanged()
{
    repaint();
    if (! workspace.hints.shows (Hints::Topic::removeNote)) return tip.hide();
    const auto chosen = selected();
    for (auto& n : notes())
        if (chosen.size() == 1 && chosen.front().start == n.start && chosen.front().pitch == n.pitch)
            tip.show (Hints::textOf (Hints::Topic::removeNote), areaOf (n).getTopRight().toInt());
}

/** Marks the note that was lit and the one that is now, and nothing else. */
void NotesCanvas::setHovered (std::optional<NoteKey> now)
{
    if (now == hovered) return;
    for (const auto& key : { std::exchange (hovered, now), now })
        if (key)
            for (auto& n : notes())
                if (n.start == key->start && n.pitch == key->pitch) repaint (areaOf (n).getSmallestIntegerContainer().expanded (1));
}

void NotesCanvas::mouseMove (const juce::MouseEvent& e)
{
    const auto hit = hitTest (e.position);
    const auto tool = workspace.tool();
    setHovered (hit ? std::optional (keyOf (*hit.note)) : std::nullopt);

    setMouseCursor (hit && tool != Tool::slice && tool != Tool::mute && hit.zone != Zone::body ? juce::MouseCursor::LeftRightResizeCursor
                    : hit && tool == Tool::slice ? juce::MouseCursor::IBeamCursor
                    : ! hit && tool == Tool::draw ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor);
}

void NotesCanvas::mouseExit (const juce::MouseEvent&)
{
    if (timeline.current() == nullptr) setHovered ({});
}

void NotesCanvas::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (timeline.wheel (e, wheel)) return;

    // The height of the rows, a pixel for a notch of a wheel or 12 points of a touchpad.
    const float both = wheel.deltaY != 0.0f ? wheel.deltaY : wheel.deltaX;
    heightRest += wheel.isSmooth ? both * 512.0 / 12.0 : both > 0.0f ? 1.0 : both < 0.0f ? -1.0 : 0.0;
    const int by = (int) heightRest;
    heightRest -= by;
    if (by == 0) return;

    const double at = (e.y + state.scrollY) / state.rows.height;
    state.rows.height = juce::jlimit (PitchRows::smallest, PitchRows::largest, state.rows.height + (wheel.isReversed ? -by : by));
    state.scrollY = at * state.rows.height - e.y;
    repaint();
    if (timeline.onMoved) timeline.onMoved();
}

//==============================================================================
Hint NotesCanvas::hintAt (juce::Point<int> p, juce::ModifierKeys mods)
{
    if (const auto* drag = timeline.current()) return { drag->describe(), { { "Alt", "Ignore grid" }, { "Esc", "Cancel" } } };
    const auto hit = hitTest (p.toFloat());
    const auto tool = workspace.tool();

    if (! hit)
    {
        const auto place = pitchName (pitchAt ((float) p.y), state.key) + ", " + barText (workspace.scene.barsIn (workspace.selection.pattern()), juce::jmax<Ticks> (0, timeAt ((float) p.x)));
        if (mods.isCommandDown())   return { place, { { "Drag", "Select" }, { "Wheel", "Zoom" } } };
        if (tool == Tool::draw)     return { place, { { "Click", "Add note" }, { "Drag", "Set length" }, { "Right drag", "Delete" } } };
        return { place, { { "Click", selected().empty() ? "Add note" : "Select none" }, { "Drag", "Select" }, { "Ctrl wheel", "Zoom" }, { "Middle drag", "Pan" } } };
    }

    const auto subject = pitchName (hit.note->pitch, state.key) + ", velocity " + juce::String (hit.note->velocity) + ", " + lengthText (workspace.scene.barsIn (workspace.selection.pattern()), hit.note->length);
    if (tool == Tool::slice)        return { subject, { { "Click", "Cut" }, { "Alt", "Ignore grid" } } };
    if (tool == Tool::mute)         return { subject, { { "Click", hit.note->mute ? "Unmute" : "Mute" } } };
    if (mods.isShiftDown())         return { subject, { { "Drag", "Copy" } } };
    if (mods.isAltDown())           return { subject, { { "Drag up or down", "Velocity" }, { "Drag sideways", "Ignore grid" } } };
    if (hit.zone != Zone::body)     return { subject, { { "Drag", "Length" }, { "Alt drag", "Ignore grid" } } };
    return { subject, { { "Drag", "Move" }, { "Drag edge", "Length" }, { "Alt drag", "Velocity" }, { "Shift drag", "Copy" }, { "Right click", "Delete" } } };
}
}
