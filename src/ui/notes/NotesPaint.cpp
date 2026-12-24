#include "NotesCanvas.h"
#include "ui/review/MarkPainter.h"
#include "ui/support/Snap.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"
#include "ui/theme/TrackColors.h"
#include <numeric>

namespace daw::ui
{
namespace
{
/** Eight steps of a fade. Rounded shapes are kept as pictures by color, and a smooth fade would fill that store. */
float inSteps (double part)     { return (float) std::ceil (part * 8.0) / 8.0f; }
}

/** Beside the grid line and as high as its row; the lowest pixel is the shade of the note. */
juce::Rectangle<float> NotesCanvas::areaOf (const Note& n) const
{
    const int left = state.axis.pixelAt (n.start) + 1, right = state.axis.pixelAt (n.start + n.length);
    return juce::Rectangle<int> (left, state.rows.yOf (n.pitch) - state.top(), juce::jmax (3, right - left), state.rows.height).toFloat();
}

/** The same for one on its way, between pixels. */
juce::Rectangle<float> NotesCanvas::areaOf (const NoteMotion::Look& l) const
{
    const auto xOf = [&] (double ticks) { return (float) ((ticks - state.axis.origin) / state.axis.ticksPerPixel); };
    const float left = xOf (l.start) + 1.0f, width = juce::jmax (3.0f, xOf (l.end) - left), height = (float) state.rows.height;
    const float smaller = 0.5f * (1.0f - (float) l.size);
    return juce::Rectangle<float> (left + (float) l.aside, (float) l.row * height - (float) state.top(), width, height).reduced (juce::jmin (3.0f, width * smaller), height * smaller);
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

    const auto bar = shown().bar();
    const auto step = visibleGrid (state.step (bar), state.axis, bar);

    for (Ticks t = snap::down (state.axis.toTicks (visible.getX() - 1), step); ; t += step)
    {
        const int x = state.axis.pixelAt (t);
        if (x > visible.getRight()) break;
        g.setColour (t % bar == 0 ? color::outline : t % notation::ticksPerBeat == 0 ? color::lineSection : color::lineGuide);
        g.fillRect (grid.down ((float) x, (float) visible.getY(), (float) visible.getHeight()));
    }

    if (shown().pattern() == 0) return;
    const int end = state.axis.pixelAt (shown().playedTo());
    g.setColour (color::ground.withAlpha (0.55f));
    g.fillRect (visible.withLeft (juce::jlimit (visible.getX(), visible.getRight(), end)));
    if (shown().playedTo() != shown().length())
    {
        g.setColour (color::outline);
        g.fillRect (end, visible.getY(), 1, visible.getHeight());
    }
    g.setColour (color::textOff);
    g.fillRect (state.axis.pixelAt (shown().length()), visible.getY(), 1, visible.getHeight());
}

/** The rest of the clip plays the pattern again. That can be seen, but isn't there to be changed. */
void NotesCanvas::paintRepeats (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    const auto* t = workspace.scene.track (shown().track());
    const auto length = shown().length(), end = shown().end();
    if (t == nullptr || length <= 0 || end <= length) return;
    g.setColour (t->color.withAlpha (0.28f));

    for (auto from = std::max (length, snap::down (timeAt ((float) visible.getX()), length)); from < std::min (end, timeAt ((float) visible.getRight())); from += length)
        for (auto n : notes())
        {
            if (n.start >= length || ! state.rows.isShown (n.pitch)) continue;
            n.length = std::min (n.length, length - n.start);
            n.start += from;
            if (n.start >= end) break;
            n.length = std::min (n.length, end - n.start);
            if (const auto area = areaOf (n).withTrimmedBottom (1.0f); area.intersects (visible.toFloat())) g.fillRect (area);
        }
}

void NotesCanvas::paintGhosts (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    const auto* p = shown().item();
    if (p == nullptr || ! state.showsGhosts) return;

    for (auto& [channel, lane] : p->notes)
    {
        const auto* t = workspace.scene.track (channel);
        if (channel == shown().track() || t == nullptr) continue;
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
    const auto* t = workspace.scene.track (shown().track());
    if (t == nullptr) return;
    const auto& colors = TrackColors::of (t->color);
    const auto clip = visible.toFloat();
    const auto drawFading = [&] (juce::Rectangle<float> area, juce::Colour c, double alpha)
    {
        const auto body = area.withTrimmedBottom (1.0f);
        fillRounded (g, body, c.withAlpha (inSteps (alpha)), cornerRadius (body.getWidth(), body.getHeight(), size::radiusNote));
    };

    state.motion.eachLeaving ([&] (const NoteMotion::Look& l, const Note& n)
    {
        if (const auto area = areaOf (l); area.intersects (clip)) drawFading (area, n.mute ? color::mutedClip : colors.forVelocity (n.velocity), l.alpha);
    });

    for (auto& n : origins)
        if (const auto area = areaOf (n).withTrimmedBottom (1.0f).reduced (0.5f); state.rows.isShown (n.pitch) && area.intersects (clip))
        {
            g.setColour (color::text3);
            g.drawRoundedRectangle (area, cornerRadius (area.getWidth(), area.getHeight(), size::radiusNote), 1.0f);
        }

    for (auto& n : notes())
    {
        if (! state.rows.isShown (n.pitch)) continue;
        const auto look = state.motion.isMoving() ? state.motion.of (placeOf (n)) : std::nullopt;
        const auto area = look ? areaOf (*look) : areaOf (n);
        // A few dragged notes are far apart, and most notes between them stay as they are.
        if (! area.intersects (clip) || ! g.clipRegionIntersects (area.getSmallestIntegerContainer().expanded (2))) continue;
        const auto key = shown().keyOf (n);
        const bool isSelected = workspace.selection.hasNote (key);

        auto c = isSelected ? colors.selected : n.mute ? color::mutedClip : hovered == key ? colors.hover : colors.forVelocity (n.velocity);
        if (look) c = c.interpolatedWith (juce::Colours::white, 0.5f * inSteps (look->light));
        if (look && look->alpha < 1.0) { drawFading (area, c, look->alpha); continue; }
        drawNote (g, area, c, isSelected);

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

/** Only an outline that is filled a little, so that it isn't taken for a note. */
void NotesCanvas::paintAim (juce::Graphics& g) const
{
    const auto* t = workspace.scene.track (shown().track());
    if (t == nullptr) return;

    if (aim.added)
    {
        const auto area = areaOf (*aim.added).withTrimmedBottom (1.0f);
        const float radius = cornerRadius (area.getWidth(), area.getHeight(), size::radiusNote);
        fillRounded (g, area, t->color.withAlpha (0.25f), radius);
        g.setColour (t->color.withAlpha (0.8f));
        g.drawRoundedRectangle (area.reduced (0.5f), radius, 1.0f);
    }

    if (aim.cut)
    {
        g.setColour (color::select);
        g.fillRect (areaOf (*aim.cut).withX ((float) state.axis.pixelAt (aim.at)).withWidth (2.0f));
    }
}

/** What a proposal would do to the notes of the lane. */
void NotesCanvas::paintMarks (juce::Graphics& g, juce::Rectangle<int> visible) const
{
    using Type = Marks::Type;
    const auto* marks = workspace.marks().notesIn (shown().pattern(), workspace.selection);
    if (marks == nullptr) return;
    const auto lane = marks->find (shown().track());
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
    paintRepeats (g, visible);
    paintGhosts (g, visible);
    paintNotes (g, visible);
    paintAim (g);
    paintMarks (g, visible);

    if (workspace.hints.shows (Hints::Topic::addNote))
    {
        // Beside what a press would add, or in the middle while the pointer is elsewhere.
        const auto text = Hints::textOf (Hints::Topic::addNote);
        auto area = getLocalBounds();
        if (aim.added)
        {
            const int width = juce::roundToInt (textWidth (text, TextStyle::body)) + 4;
            area = areaOf (*aim.added).toNearestInt();
            area = area.getRight() + 10 + width <= getWidth() ? area.withX (area.getRight() + 10).withWidth (width) : area.withX (area.getX() - 10 - width).withWidth (width);
        }
        g.setColour (color::text2);
        drawText (g, text, TextStyle::body, area, juce::Justification::centred);
    }

    if (cutLine)
    {
        g.setColour (color::select);
        g.drawLine ({ { (float) state.axis.toX (cutLine->first.time), cutLine->first.y - (float) state.top() }, { (float) state.axis.toX (cutLine->second.time), cutLine->second.y - (float) state.top() } }, 1.5f);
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

//==============================================================================
void NotesCanvas::repaintNote (const Note& n, int margin)
{
    if (state.rows.isShown (n.pitch)) repaint (areaOf (n).getSmallestIntegerContainer().expanded (margin));
}

/** Many small areas cost more than one around them. */
void NotesCanvas::repaintAll (const std::vector<juce::Rectangle<int>>& areas)
{
    if (areas.size() <= 48) for (const auto& area : areas) repaint (area);
    else                    repaint (std::accumulate (areas.begin() + 1, areas.end(), areas.front(), [] (auto a, auto& b) { return a.getUnion (b); }));
}

/** Goes on with the notes that aren't at their places yet, and marks those that look different. */
void NotesCanvas::moveNotes (double seconds)
{
    if (! state.motion.isMoving()) return noteSteps.rest();
    std::vector<juce::Rectangle<int>> areas;

    state.motion.step (noteSteps.next (seconds), state.axis.ticksPerPixel, [&] (const NoteMotion::Look& last, const NoteMotion::Look& look, bool isLast)
    {
        const auto from = areaOf (last), to = areaOf (look);
        const auto differs = [] (float a, float b) { return std::abs (a - b) >= 0.25f; };       // half a pixel of a fine screen
        if (! isLast && inSteps (last.light) == inSteps (look.light) && inSteps (last.alpha) == inSteps (look.alpha) && ! differs (from.getX(), to.getX())
             && ! differs (from.getY(), to.getY()) && ! differs (from.getRight(), to.getRight()) && ! differs (from.getBottom(), to.getBottom())) return false;
        const auto before = from.getSmallestIntegerContainer().expanded (2), now = to.getSmallestIntegerContainer().expanded (2);
        if (before.intersects (now)) areas.push_back (before.getUnion (now));
        else                         areas.insert (areas.end(), { before, now });
        return true;
    });

    repaintAll (areas);
}

juce::Range<int> NotesCanvas::notesChanged()
{
    Drawn now { shown().pattern(), shown().track(), shown().length(), shown().playedTo(), notes() };
    for (auto& n : now.notes) now.selected.push_back (shown().isSelected (n));
    if (const auto* p = shown().item())
        for (auto& lane : p->notes) if (lane.first != now.track) now.others.insert (lane);

    const auto before = std::exchange (drawn, std::move (now));
    const bool wasMoving = state.motion.isMoving(), isSame = before.pattern == drawn.pattern && before.track == drawn.track;
    if (! isSame) state.motion.clear();
    else if (before.notes != drawn.notes) state.motion.change (before.notes, drawn.notes, state.rows, workspace.session.isInGesture());

    if (! isSame || before.length != drawn.length || before.playedTo != drawn.playedTo || before.others != drawn.others || before.notes.empty() != drawn.notes.empty()
         || (wasMoving && ! state.motion.isMoving()))
    {
        repaint();
        return { 0, getWidth() };
    }

    juce::Range<int> width;
    std::vector<juce::Rectangle<int>> areas;
    const auto mark = [&] (const Note& n)
    {
        const auto area = areaOf (n).getSmallestIntegerContainer().expanded (2);
        if (state.rows.isShown (n.pitch)) areas.push_back (area);
        width = width.isEmpty() ? area.getHorizontalRange() : width.getUnionWith (area.getHorizontalRange());
    };

    std::size_t a = 0, b = 0;
    while (a < before.notes.size() || b < drawn.notes.size())
    {
        const bool hasBoth = a < before.notes.size() && b < drawn.notes.size();
        const auto order = hasBoth ? placeOf (before.notes[a]) <=> placeOf (drawn.notes[b]) : a < before.notes.size() ? std::strong_ordering::less : std::strong_ordering::greater;
        if (order < 0)      mark (before.notes[a++]);
        else if (order > 0) mark (drawn.notes[b++]);
        else
        {
            if (before.notes[a] != drawn.notes[b] || before.selected[a] != drawn.selected[b]) { mark (before.notes[a]); mark (drawn.notes[b]); }
            ++a, ++b;
        }
    }

    if (! width.isEmpty()) state.motion.each ([&] (const NoteMotion::Look& l) { areas.push_back (areaOf (l).getSmallestIntegerContainer().expanded (2)); });
    repaintAll (areas);
    return width;
}

void NotesCanvas::setMarquee (juce::Rectangle<int> area)
{
    if (area == marquee) return;
    repaint (marquee.expanded (2));
    marquee = area;
    repaint (marquee.expanded (2));
}

void NotesCanvas::setOrigins (NoteList list)
{
    if (list == origins) return;
    std::vector<juce::Rectangle<int>> areas;
    const auto mark = [&] { for (auto& n : origins) if (state.rows.isShown (n.pitch)) areas.push_back (areaOf (n).getSmallestIntegerContainer().expanded (2)); };
    mark();
    origins = std::move (list);
    mark();
    repaintAll (areas);
}

juce::Rectangle<int> NotesCanvas::areaOf (const std::pair<Place, Place>& line) const
{
    const auto pointOf = [&] (const Place& p) { return juce::Point<float> ((float) state.axis.toX (p.time), p.y - (float) state.top()); };
    return juce::Rectangle<float> (pointOf (line.first), pointOf (line.second)).getSmallestIntegerContainer().expanded (2);
}

void NotesCanvas::setCutLine (std::optional<std::pair<Place, Place>> line)
{
    if (cutLine) repaint (areaOf (*cutLine));
    cutLine = line;
    if (cutLine) repaint (areaOf (*cutLine));
}

void NotesCanvas::setAim (Aim now)
{
    if (now == aim) return;
    const auto mark = [this] { for (auto* n : { &aim.added, &aim.cut }) if (*n) repaintNote (**n); };
    if (workspace.hints.shows (Hints::Topic::addNote)) repaint();       // its text follows
    mark();
    aim = std::move (now);
    mark();
    state.pointedPitch = aim.added ? aim.added->pitch : -1;
}
}
