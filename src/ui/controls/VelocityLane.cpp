#include "VelocityLane.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"
#include "ui/theme/TrackColours.h"

namespace daw::ui
{
VelocityLane::VelocityLane (Workspace& w, std::function<float (Ticks)> x) : workspace (w), toX (std::move (x))
{
    setOpaque (true);
    setTitle ("Velocity");
}

void VelocityLane::setChannel (int track)
{
    if (std::exchange (channel, track) != track) repaint();
}

const NoteList& VelocityLane::notes() const
{
    static const NoteList none;
    const auto* p = workspace.scene.pattern (workspace.selection.pattern());
    if (p == nullptr) return none;
    const auto lane = p->notes.find (channel);
    return lane != p->notes.end() ? lane->second : none;
}

float VelocityLane::yOf (int velocity) const
{
    return (float) topGap + (float) (getHeight() - topGap - bottomGap) * (1.0f - (float) velocity / 127.0f);
}

int VelocityLane::velocityAt (float y) const
{
    return juce::jlimit (1, 127, juce::roundToInt (127.0f * (1.0f - (y - (float) topGap) / (float) (getHeight() - topGap - bottomGap))));
}

void VelocityLane::paint (juce::Graphics& g)
{
    const auto visible = g.getClipBounds();
    g.fillAll (colour::canvas);
    const PixelGrid grid (g);
    g.setColour (colour::sinkEdge);         // it lies lower than the grid above it
    g.fillRect (grid.across ((float) visible.getX(), 0.0f, (float) visible.getWidth()));
    g.setColour (colour::lineGuide);
    g.fillRect (grid.across ((float) visible.getX(), yOf (64), (float) visible.getWidth()));

    const auto* t = workspace.scene.track (channel);
    if (t == nullptr) return;
    const bool hasSelection = ! workspace.selection.notes().empty();

    const auto isSelected = [&] (const Note& n) { return hasSelection && workspace.selection.hasNote ({ channel, n.start, n.pitch }); };
    const auto colourOf = [&] (const Note& n) { return isSelected (n) ? colour::select : n.mute ? colour::mutedClip : n.start == hovered ? TrackColours::of (t->colour).hover : t->colour; };

    // The dots of a chord stand on one stem from loud to quiet, each with a rim above the next.
    // Ones that differ by less than can be seen are drawn as one, and selected ones come on top.
    constexpr float leastDistance = 3.0f;
    std::vector<const Note*> chord;
    const auto& all = notes();
    for (auto first = all.begin(), end = first; first != all.end(); first = end)
    {
        end = std::find_if (first, all.end(), [&] (auto& n) { return n.start != first->start; });
        const float x = std::round (toX (first->start));    // stem and dots have to agree
        if (x < (float) visible.getX() - 8.0f || x > (float) visible.getRight() + 8.0f) continue;

        chord.clear();
        for (auto n = first; n != end; ++n) chord.push_back (&*n);
        std::sort (chord.begin(), chord.end(), [&] (auto* a, auto* b) { return std::pair (isSelected (*a), -a->velocity) < std::pair (isSelected (*b), -b->velocity); });

        const Note* before = nullptr;
        for (const auto* n : chord)
        {
            const auto c = colourOf (*n);
            const float y = yOf (n->velocity);
            if (before != nullptr && colourOf (*before) == c && y - yOf (before->velocity) < leastDistance) continue;
            before = n;
            drawDot (g, { x, y }, 9.4f, colour::canvas);
            g.setColour (c);
            g.fillRect (x - 1.0f, y, 2.0f, (float) (getHeight() - bottomGap) - y);
            drawDot (g, { x, y }, 7.0f, c);
        }
    }

    if (drag)
    {
        g.setColour (colour::text);
        drawText (g, juce::String (lastVelocity), TextStyle::small, juce::Rectangle<int> ((int) last.x + 10, juce::jlimit (0, getHeight() - 14, (int) last.y - 7), 30, 14));
    }
}

Ticks VelocityLane::noteNear (float x) const
{
    Ticks closest = -1;
    float distance = (float) reach + 0.5f;
    for (auto& n : notes())
        if (const float d = std::abs (toX (n.start) - x); d < distance) { distance = d; closest = n.start; }
    return closest;
}

void VelocityLane::setHovered (Ticks t)         { if (std::exchange (hovered, t) != t) repaint(); }
void VelocityLane::mouseMove (const juce::MouseEvent& e)     { setHovered (noteNear (e.position.x)); }

void VelocityLane::mouseDown (const juce::MouseEvent& e)
{
    if (drag || notes().empty() || ! e.mods.isLeftButtonDown()) return;
    drag.emplace (workspace, workspace.selection.pattern(), "Draw velocity");
    edited = drag->notesBefore (channel);
    last = e.position;
    drawTo (e.position);
}

void VelocityLane::drawTo (juce::Point<float> to)
{
    lastVelocity = velocityAt (to.y);
    const auto& selection = workspace.selection;
    const bool onlySelected = ! selection.notes().empty();
    const auto left = juce::jmin (last.x, to.x) - (float) reach, right = juce::jmax (last.x, to.x) + (float) reach;

    for (auto& n : edited)
    {
        const float x = toX (n.start);
        if (x < left || x > right || (onlySelected && ! selection.hasNote ({ channel, n.start, n.pitch }))) continue;

        // Notes the pointer jumped over follow the line between its last two places.
        const float along = std::abs (to.x - last.x) < 1.0f ? 1.0f : juce::jlimit (0.0f, 1.0f, (x - last.x) / (to.x - last.x));
        n.velocity = velocityAt (last.y + (to.y - last.y) * along);
    }

    last = to;
    if (const auto status = drag->update ({ { channel, edited } }); ! status) workspace.report (status.error());
    repaint();
}

void VelocityLane::mouseDrag (const juce::MouseEvent& e)     { if (drag) drawTo (e.position); }

void VelocityLane::mouseUp (const juce::MouseEvent&)
{
    if (drag) drag->commit();
    drag.reset();
    repaint();
}

bool VelocityLane::cancelDrag()
{
    if (! drag) return false;
    drag.reset();
    repaint();
    return true;
}

Hint VelocityLane::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const auto start = noteNear ((float) p.x);
    for (auto& n : notes())
        if (n.start == start) return { "Velocity " + juce::String (n.velocity), { { "Drag", "Set" }, { "Drag across", "Draw several" } } };
    return { "Velocity", { { "Drag across", "Draw" } } };
}
}
