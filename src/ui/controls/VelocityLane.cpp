#include "VelocityLane.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"
#include "ui/theme/TrackColors.h"

namespace daw::ui
{
/** Draws a line across the stems. Places are counted from the start of the pattern, so that the
    line goes on where it was when the view scrolls below it. */
class VelocityLane::Drawing final : public CanvasDrag
{
public:
    Drawing (VelocityLane& l, const juce::MouseEvent& e)
        : lane (l), change (l.workspace, l.shown.pattern(), "Draw velocity"), edited (change.notesBefore (l.shown.track())), last (placeOf (e))
    {
        // One selected note, such as the one just written, holds back the others only where it is pressed itself.
        const auto selected = l.shown.selected();
        onlySelected = selected.size() > 1 || (selected.size() == 1 && l.noteNear (e.position.x) == selected.front().start);
    }

    void pass (const juce::MouseEvent& e) override
    {
        const auto to = placeOf (e);
        const auto left = juce::jmin (last.x, to.x) - (float) reach, right = juce::jmax (last.x, to.x) + (float) reach, start = lane.toX (0);

        for (auto& n : edited)
        {
            const float x = lane.toX (n.start) - start;
            if (x < left || x > right || (onlySelected && ! lane.shown.isSelected (n))) continue;

            // Notes the pointer jumped over follow the line between its last two places.
            const float along = std::abs (to.x - last.x) < 1.0f ? 1.0f : juce::jlimit (0.0f, 1.0f, (x - last.x) / (to.x - last.x));
            n.velocity = lane.velocityAt (last.y + (to.y - last.y) * along);
        }

        last = to;
    }

    void move (const juce::MouseEvent& e) override
    {
        pass (e);
        if (const auto status = change.update ({ { lane.shown.track(), edited } }); ! status) lane.workspace.report (status.error());
        lane.repaint();
    }

    void finish() override                      { change.commit(); }
    juce::String describe() const override      { return "Velocity " + juce::String (lane.velocityAt (last.y)); }
    Edges edges() const override                { return Edges::sideways; }

private:
    VelocityLane& lane;
    NoteDrag change;
    NoteList edited;
    juce::Point<float> last;
    bool onlySelected = false;

    juce::Point<float> placeOf (const juce::MouseEvent& e) const    { return e.position.translated (-lane.toX (0), 0.0f); }
};

//==============================================================================
VelocityLane::VelocityLane (Workspace& w, const ShownNotes& s, Timeline& t, std::function<float (Ticks)> x) : workspace (w), shown (s), timeline (t), toX (std::move (x))
{
    setOpaque (true);
    setTitle ("Velocity");
}

float VelocityLane::yOf (int velocity) const
{
    const float gap = (float) bottomGap + openness() * (float) (topGap - bottomGap);        // a dot needs more room than the end of a stem
    return gap + ((float) (getHeight() - bottomGap) - gap) * (1.0f - (float) velocity / 127.0f);
}

int VelocityLane::velocityAt (float y) const
{
    return juce::jlimit (1, 127, juce::roundToInt (127.0f * (1.0f - (y - (float) topGap) / (float) (getHeight() - topGap - bottomGap))));
}

void VelocityLane::paint (juce::Graphics& g)
{
    const auto visible = g.getClipBounds();
    g.fillAll (color::canvas);
    const PixelGrid grid (g);
    g.setColour (color::sinkEdge);          // it lies lower than the grid above it
    g.fillRect (grid.across ((float) visible.getX(), 0.0f, (float) visible.getWidth()));
    g.setColour (color::lineGuide);
    if (! isFolded()) g.fillRect (grid.across ((float) visible.getX(), yOf (64), (float) visible.getWidth()));

    const auto* t = workspace.scene.track (shown.track());
    if (t == nullptr) return;
    const bool hasSelection = ! shown.selected().empty();
    const auto isSelected = [&] (const Note& n) { return hasSelection && shown.isSelected (n); };
    const auto colorOf = [&] (const Note& n) { return isSelected (n) ? color::select : n.mute ? color::mutedClip : n.start == hovered ? TrackColors::of (t->color).hover : t->color; };

    // The dots of a chord stand on one stem from loud to quiet, each with a rim above the next.
    // Ones that differ by less than can be seen are drawn as one, and selected ones come on top.
    constexpr float leastDistance = 3.0f;
    std::vector<const Note*> chord;
    const auto& all = shown.notes();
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
            const auto c = colorOf (*n);
            const float y = yOf (n->velocity);
            if (before != nullptr && colorOf (*before) == c && y - yOf (before->velocity) < leastDistance) continue;
            before = n;

            // The dots grow while the lane opens.
            if (! isFolded()) drawDot (g, { x, y }, 2.4f + 7.0f * openness(), color::canvas);
            g.setColour (c);
            g.fillRect (x - 1.0f, y, 2.0f, (float) (getHeight() - bottomGap) - y);
            if (! isFolded()) drawDot (g, { x, y }, 2.0f + 5.0f * openness(), c);
        }
    }
}

Ticks VelocityLane::noteNear (float x) const
{
    Ticks closest = -1;
    float distance = (float) reach + 0.5f;
    for (auto& n : shown.notes())
        if (const float d = std::abs (toX (n.start) - x); d < distance) { distance = d; closest = n.start; }
    return closest;
}

void VelocityLane::setHovered (Ticks t)         { if (std::exchange (hovered, t) != t) repaint(); }
void VelocityLane::mouseMove (const juce::MouseEvent& e)     { setHovered (noteNear (e.position.x)); }

void VelocityLane::mouseDown (const juce::MouseEvent& e)
{
    if (isFolded() && onOpen) return onOpen();
    if (timeline.current() == nullptr && ! shown.notes().empty() && e.mods.isLeftButtonDown()) timeline.press (std::make_unique<Drawing> (*this, e), e);
}

void VelocityLane::mouseDrag (const juce::MouseEvent& e)     { timeline.drag (e); }
void VelocityLane::mouseUp (const juce::MouseEvent& e)       { timeline.release (e); }

Hint VelocityLane::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (isFolded()) return { "Velocity", { { "Click", "Open" } } };
    const auto start = noteNear ((float) p.x);
    for (auto& n : shown.notes())
        if (n.start == start) return { "Velocity " + juce::String (n.velocity), { { "Drag", "Set" }, { "Drag across", "Draw several" } } };
    return { "Velocity", { { "Drag across", "Draw" } } };
}
}
