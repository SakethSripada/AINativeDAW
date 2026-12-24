#include "ArrangementDrag.h"
#include "ArrangementDrags.h"
#include "Blade.h"
#include "commands/ClipCommands.h"
#include "ui/support/TimeText.h"
#include <set>

namespace daw::ui
{
namespace
{
/** Cuts the clip that was pressed, and every other one that the line crosses while it is dragged
    up or down. The right-hand pieces of note clips get notes of their own. */
class BladeDrag final : public ArrangementDrag
{
public:
    BladeDrag (ArrangementCanvas& c, const juce::MouseEvent& e) : ArrangementDrag (c), pressedY (c.toContent (e.getPosition()).y)
    {
        const auto hit = hitAt (e);
        for (auto& row : c.layout.rows())
            for (auto& block : c.layout.blocks (c.layout.indexOf (row)))
            {
                const auto [top, bottom] = ArrangementLayout::heightsOf (row, block);
                pieces.push_back ({ block.clip, block.start, block.end, top, bottom, block.isAudio });
                if (&block == hit.block) pressed = pieces.back();
            }
    }

    ~BladeDrag() override                       { canvas.setBlade ({}); }
    bool actsAtOnce() const override            { return true; }

    void move (const juce::MouseEvent& e) override
    {
        latest = e.position;
        const auto at = blade::placeIn (pressed.start, pressed.end, timeAt (e), canvas.grid (e.mods), scene().bars());
        if (! at) { workspace.report ({ "this clip is too short to cut" }); return; }

        const int y = canvas.toContent (e.getPosition()).y, from = std::min (pressedY, y), to = std::max (pressedY, y);
        ArrangementCanvas::BladeLine line { *at, pressed.top, pressed.bottom };
        std::set<std::pair<int, bool>> crossed { { pressed.clip, pressed.isAudio } };
        const auto add = [&] (int clip, Ticks start, Ticks end, bool isAudio)
        {
            const bool isCut = *at >= start + blade::shortest && *at <= end - blade::shortest;
            if (isCut) crossed.insert ({ clip, isAudio });
            return isCut;
        };

        if (e.mods.isShiftDown())
        {
            line = { *at, 0, canvas.layout.totalHeight() };
            for (auto& c : before) add (c.number, c.start, c.end(), c.audio.has_value());
        }
        else if (isRealDrag (e))
        {
            for (auto& p : pieces)
                if (p.top <= to && p.bottom >= from && add (p.clip, p.start, p.end, p.isAudio))
                {
                    line.top = std::min (line.top, p.top);
                    line.bottom = std::max (line.bottom, p.bottom);
                }
        }

        canvas.setBlade (line);
        if (change && *at == lastAt && crossed == lastCrossed) return;
        lastAt = *at;
        lastCrossed = crossed;
        begin (crossed.size() > 1 ? "Slice clips" : "Slice clip");
        check (change->updateWith ([&] (commands::Transaction& t) { return cut (t, crossed, positionOf (*at)); }));
        text = "Cut at bar " + barText (scene(), *at) + (crossed.size() > 1 ? ", " + juce::String (crossed.size()) + " clips" : juce::String());
    }

    void finish() override
    {
        if (! change) return;
        ArrangementDrag::finish();
        const auto at = canvas.toContent (latest.toInt());
        if (const auto hit = canvas.layout.hitTest (at, canvas.state.axis)) workspace.selection.selectClip (hit.block->clip, canvas.layout.rowAt (at.y)->track, hit.block->pattern);
    }

private:
    struct Piece { int clip = 0; Ticks start = 0, end = 0; int top = 0, bottom = 0; bool isAudio = false; };

    const std::vector<ClipItem> before = scene().clipList();    // the gesture starts from here each time
    std::vector<Piece> pieces;
    Piece pressed;
    int pressedY;
    juce::Point<float> latest;
    Ticks lastAt = -1;
    std::set<std::pair<int, bool>> lastCrossed;

    static Status cut (commands::Transaction& t, const std::set<std::pair<int, bool>>& clips, notation::Position at)
    {
        for (auto [clip, isAudio] : clips)
        {
            const auto second = commands::ClipSplit::run (t, { { clip }, at });
            if (! second) return second.error();
            if (isAudio) continue;
            if (const auto own = commands::ClipUnique::run (t, { { *second } }); ! own) return own.error();
        }

        return Ok {};
    }
};
}

std::unique_ptr<CanvasDrag> makeSliceDrag (ArrangementCanvas& c, const juce::MouseEvent& e)     { return std::make_unique<BladeDrag> (c, e); }
}
