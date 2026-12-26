#include "ArrangementDrag.h"
#include "ArrangementDrags.h"
#include "commands/ClipCommands.h"
#include "commands/PatternCommands.h"
#include "ui/support/TimeText.h"

namespace daw::ui
{
namespace
{
/** Places what the outline showed, and more of the same end to end as far as it is dragged. */
class PaintDrag final : public ArrangementDrag
{
public:
    PaintDrag (ArrangementCanvas& c, const ArrangementCanvas::Stamp& s) : ArrangementDrag (c), stamp (s) {}

    void move (const juce::MouseEvent& e) override
    {
        const Ticks t = isRealDrag (e) ? timeAt (e) : stamp.start;
        const auto stepsTo = [&] (Ticks distance) { return (distance >= 0 ? distance : distance - stamp.step + 1) / stamp.step; };
        const Ticks from = std::max (std::min<Ticks> (0, stepsTo (t - stamp.start)), -(stamp.start / stamp.step)), to = std::max<Ticks> (0, stepsTo (t - stamp.start));
        if (change && from == first && to == last) return;
        first = from;
        last = to;
        begin (first == last ? "Add clip" : "Add clips");
        check (change->updateWith ([this] (commands::Transaction& t2) { return stamp.source != 0 ? copy (t2) : add (t2); }));
        text = "Bar " + barText (scene(), stamp.start + first * stamp.step) + (first == last ? ", " + lengthText (scene(), stamp.length) : ", " + juce::String (last - first + 1) + " clips");
    }

    bool actsAtOnce() const override            { return true; }
    Edges edges() const override                { return Edges::sideways; }

    void finish() override
    {
        ArrangementDrag::finish();
        if (const auto* made = scene().clip (latest)) workspace.selection.selectClip (made->number, made->owner, made->pattern);
    }

private:
    const ArrangementCanvas::Stamp stamp;
    const std::vector<ClipItem> others = scene().clipList();        // the gesture starts from here each time
    Ticks first = 0, last = 0;
    int latest = 0;

    /** What it goes over is cut or stays, as with any clip that is put somewhere by hand. */
    Status copy (commands::Transaction& t)
    {
        const auto done = commands::ClipCopy::run (t, { { { stamp.source } }, positionOf (stamp.start + first * stamp.step), (int) (last - first + 1), canvas.state.over(), canvas.state.movesAutomation });
        for (auto& c : t.changes()) if (c.type == commands::Change::Type::added && c.object.kind == Kind::clip && t.project.exists (c.object)) latest = c.object.number;
        return done;
    }

    /** New clips are empty, so they only fill the room that others leave. */
    Status add (commands::Transaction& t)
    {
        const auto pattern = commands::PatternAdd::run (t, { TrackRef { stamp.track }, commands::Beats { stamp.step }, {}, {} });
        if (! pattern) return pattern.error();

        for (Ticks i = first; i <= last; ++i)
        {
            const Ticks at = stamp.start + i * stamp.step;
            const auto room = i == 0 ? std::optional (TimeRange { at, at + stamp.length }) : ArrangementCanvas::roomIn (others, stamp.track, at, at + stamp.step, at);
            if (! room) continue;
            const auto clip = commands::ClipPlace::run (t, { *pattern, positionOf (room->start), commands::Beats { room->end - room->start }, commands::Beats { room->start - at } });
            if (! clip) return clip.error();
            latest = clip->number;
        }

        return Ok {};
    }
};
}

std::unique_ptr<CanvasDrag> makePaintDrag (ArrangementCanvas& c, const ArrangementCanvas::Stamp& s)     { return std::make_unique<PaintDrag> (c, s); }

//==============================================================================
std::optional<TimeRange> ArrangementCanvas::roomIn (const std::vector<ClipItem>& clips, int track, Ticks start, Ticks end, Ticks pointer)
{
    for (auto& c : clips)
    {
        if (c.owner != track || c.end() <= start || c.start >= end) continue;
        if (c.end() <= pointer || c.start <= start) start = std::max (start, c.end());
        else end = std::min (end, c.start);
    }

    return end - start >= notation::ticksPerBeat / 8 ? std::optional (TimeRange { start, end }) : std::nullopt;
}

std::optional<ArrangementCanvas::Stamp> ArrangementCanvas::stampAt (juce::Point<float> p, juce::ModifierKeys mods, bool isNew) const
{
    const auto at = toContent (p.toInt());
    const auto* row = layout.rowAt (at.y);
    const auto& scene = workspace.scene;
    const auto* track = row != nullptr ? scene.track (row->track) : nullptr;
    if (track == nullptr || (track->isGroup && track->children == 0) || layout.hitTest (at, state.axis)) return {};

    const auto& bars = scene.bars();
    const auto step = grid (mods);
    const auto pointer = std::max<Ticks> (0, state.axis.toTicks (p.x));

    // A clip that is made with one double click starts with the bar, and not in the middle of it.
    const auto start = isNew && ! mods.isAltDown() ? bars.startOf (bars.barAt (pointer)) : bars.snapDown (pointer, step);

    if (! isNew)
        for (int n : workspace.selection.clips())
            if (const auto* c = scene.clip (n); c != nullptr && c->owner == track->number) return Stamp { track->number, start, c->length, c->length, n };

    const auto usual = std::max (step, bars.at (start).meter.bar());
    const auto room = roomIn (scene.clipList(), track->number, start, start + usual, pointer);
    if (! room) return {};
    return Stamp { track->number, room->start, room->end - room->start, usual, 0 };
}

void ArrangementCanvas::setStamp (std::optional<Stamp> s)
{
    if (s == stamp) return;
    const auto mark = [this] { if (stamp) repaint (areaOf (*stamp).getSmallestIntegerContainer().expanded (2)); };
    mark();
    stamp = s;
    mark();
}

juce::Rectangle<float> ArrangementCanvas::areaOf (const Stamp& s) const
{
    const auto* row = layout.rowOf (s.track);
    if (row == nullptr) return {};
    ArrangementLayout::Block block;
    block.start = s.start;
    block.end = s.start + s.length;
    return areaOf (*row, block);
}
}
