#include "ArrangementDrag.h"
#include "ArrangementDrags.h"
#include "commands/ClipCommands.h"
#include "commands/TrackSound.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"
#include <set>

namespace daw::ui
{
namespace
{
//==============================================================================
class MoveDrag final : public ArrangementDrag
{
public:
    /** More of them take longer to change than there is between two frames. */
    static constexpr std::size_t mostAtOnce = 12;

    MoveDrag (ArrangementCanvas& c, int clip, const juce::MouseEvent& e, std::vector<int> selected)
        : ArrangementDrag (c), pressed (clip), selectedBefore (std::move (selected)), clips (c.workspace.selection.clips()), isCopy (e.mods.isShiftDown()), grabbedAt (timeAt (e))
    {
        first = grabbedStart = scene().clip (clip)->start;
        for (int n : clips) if (const auto* item = scene().clip (n)) first = std::min (first, item->start);
        for (auto& item : scene().clipList()) before.insert (item.number);

        // Another track is possible unless that would put clips of several tracks on one, or the notes of a group on a track.
        homeTrack = lastTrack = scene().clip (clip)->owner;
        areAudio = std::all_of (clips.begin(), clips.end(), [&] (int n) { const auto* item = scene().clip (n); return item == nullptr || item->audio; });
        canChangeTrack = ! isCopy && std::all_of (clips.begin(), clips.end(), [&] (int n)
        {
            const auto* item = scene().clip (n);
            const auto* owner = item != nullptr ? scene().track (item->owner) : nullptr;
            return item == nullptr || (item->owner == homeTrack && owner != nullptr && ! owner->isGroup);
        });
    }

    void move (const juce::MouseEvent& e) override
    {
        if (! change && ! isRealDrag (e)) return;

        // The clip under the pointer lands on the grid and the others keep their distance to it.
        const auto target = canvas.snappedClip (grabbedStart + timeAt (e) - grabbedAt, e.mods);
        const auto distance = std::max (target - grabbedStart, -first);
        const int track = trackUnder (e);
        if (change && distance == lastDistance && track == lastTrack) return;
        const bool isFirst = ! change;
        begin (isCopy ? "Copy clips" : "Move clips");
        lastDistance = distance;
        lastTrack = track;
        text = "Bar " + barText (scene(), grabbedStart + distance) + ", " + distanceText (scene(), distance);
        if (clips.size() <= mostAtOnce) return apply();

        if (isFirst) canvas.carry (clips, isCopy);
        canvas.carryTo (distance, canChangeTrack ? track : 0);
        isWaiting = true;
    }

    void rest() override                        { if (isWaiting) apply(); }

    void finish() override
    {
        if (isWaiting) apply();
        canvas.endCarrying();
        ArrangementDrag::finish();
        if (! change)
        {
            // A click with Shift adds the clip to those that were selected, or takes it out.
            if (! isCopy) return;
            if (std::erase (selectedBefore, pressed) == 0) selectedBefore.push_back (pressed);
            return workspace.selection.setClips (std::move (selectedBefore));
        }

        if (isCopy) return workspace.selection.setClips (copies());

        // On another track it can have got notes of its own.
        const auto* c = scene().clip (pressed);
        if (c == nullptr || lastTrack == homeTrack) return;
        workspace.selection.selectClip (pressed, c->owner, c->pattern);
        workspace.selection.setClips (clips);
    }

    ~MoveDrag() override                        { canvas.endCarrying(); }

private:
    const int pressed;
    std::vector<int> selectedBefore, clips;
    std::set<int> before;
    bool isCopy, canChangeTrack = false, areAudio = false, isWaiting = false;        // for the project to hear of the latest place
    int homeTrack = 0, lastTrack = 0;
    Ticks grabbedAt, grabbedStart = 0, first = 0, lastDistance = 0;

    std::vector<int> copies() const
    {
        std::vector<int> numbers;
        for (auto& c : scene().clipList()) if (before.count (c.number) == 0) numbers.push_back (c.number);
        return numbers;
    }

    void apply()
    {
        const auto distance = lastDistance;
        const int track = lastTrack;
        isWaiting = false;
        const auto to = positionOf (first + distance);
        if (isCopy) check (change->update<commands::ClipCopy> ({ refsOf (clips), to, 1, canvas.state.over(), canvas.state.movesAutomation }));
        else        check (change->update<commands::ClipMove> ({ refsOf (clips), to, track != homeTrack ? std::optional (TrackRef { track }) : std::nullopt, canvas.state.over(), canvas.state.movesAutomation }));
        if (canvas.isCarrying()) canvas.carriedArrived (isCopy ? copies() : clips, distance);
    }

    int trackUnder (const juce::MouseEvent& e) const
    {
        const auto* row = canChangeTrack ? canvas.layout.rowAt (canvas.toContent (e.getPosition()).y) : nullptr;
        if (row == nullptr || row->isGroup) return lastTrack;

        // Notes need something that plays them.
        const auto& project = workspace.session.project();
        const auto* track = project.track (row->track);
        const auto kind = track != nullptr ? commands::kindOf (project, *track) : commands::TrackKind::returns;
        const bool takesNotes = kind != commands::TrackKind::audio && kind != commands::TrackKind::returns;
        return takesNotes || areAudio ? row->track : lastTrack;
    }
};

//==============================================================================
class TrimDrag final : public ArrangementDrag
{
public:
    TrimDrag (ArrangementCanvas& c, int n, bool end) : ArrangementDrag (c), number (n), isEnd (end), original (*scene().clip (n)) {}

    void move (const juce::MouseEvent& e) override
    {
        if (pressedAt < 0) pressedAt = timeAt (e);
        if (! change && ! isRealDrag (e)) return;
        const auto least = std::max<Ticks> (canvas.grid (e.mods), notation::ticksPerBeat / 8);
        const auto moved = canvas.snappedClip ((isEnd ? original.end() : original.start) + timeAt (e) - pressedAt, e.mods);
        auto edge = isEnd ? std::max (moved, original.start + std::min (least, original.length)) : std::min (moved, original.end() - std::min (least, original.length));
        if (change && edge == lastEdge) return;
        begin (isEnd ? "Set clip end" : "Set clip start");
        lastEdge = edge;

        commands::ClipTrim::Args args { ClipRef { number }, {}, {}, canvas.state.over() };
        (isEnd ? args.end : args.start) = positionOf (edge);
        check (change->update<commands::ClipTrim> (args));
        // Audio may stop short of the pointer, at the end of its file.
        if (const auto* now = scene().clip (number)) edge = isEnd ? now->end() : now->start;
        text = (isEnd ? "Ends at bar " : "Starts at bar ") + barText (scene(), edge) + ", "
                 + lengthText (scene(), isEnd ? edge - original.start : original.end() - edge);
    }

    juce::MouseCursor cursor() const override   { return juce::MouseCursor::LeftRightResizeCursor; }
    Edges edges() const override                { return Edges::sideways; }

private:
    int number;
    bool isEnd;
    ClipItem original;
    Ticks pressedAt = -1, lastEdge = -1;
};

//==============================================================================
class FadeDrag final : public ArrangementDrag
{
public:
    FadeDrag (ArrangementCanvas& c, int n, bool out) : ArrangementDrag (c), number (n), isOut (out), original (*scene().clip (n)) {}

    void move (const juce::MouseEvent& e) override
    {
        if (pressedAt < 0) pressedAt = timeAt (e);
        if (! change && ! isRealDrag (e)) return;
        const auto moved = timeAt (e) - pressedAt;
        const auto& audio = *original.audio;
        const auto fade = juce::jlimit<Ticks> (0, original.length - (isOut ? audio.fadeIn : audio.fadeOut), isOut ? audio.fadeOut - moved : audio.fadeIn + moved);
        const int ms = juce::roundToInt ((double) fade / (double) notation::ticksPerBeat * 60000.0 / scene().tempoAt (original.start));
        begin (isOut ? "Fade out" : "Fade in");
        check (change->update ({ { { Kind::clip, number }, isOut ? "fadeOut" : "fadeIn", std::to_string (ms) + "ms" } }));
        text = (isOut ? "Fade out " : "Fade in ") + juce::String (ms) + " ms";
    }

    juce::MouseCursor cursor() const override   { return juce::MouseCursor::LeftRightResizeCursor; }
    Edges edges() const override                { return Edges::sideways; }

private:
    int number;
    bool isOut;
    ClipItem original;
    Ticks pressedAt = -1;
};

class GainDrag final : public ArrangementDrag
{
public:
    GainDrag (ArrangementCanvas& c, int n) : ArrangementDrag (c), number (n), original (juce::Decibels::gainToDecibels (scene().clip (n)->audio->gain)) {}

    void move (const juce::MouseEvent& e) override
    {
        if (! change && ! isRealDrag (e)) return;
        const double perPixel = e.mods.isShiftDown() ? 0.05 : 0.2;
        const double level = juce::jlimit (-60.0, 24.0, std::round ((original + (e.mouseDownPosition.y - e.position.y) * perPixel) * 10.0) / 10.0);
        begin ("Set clip gain");
        check (change->update ({ { { Kind::clip, number }, "gain", juce::String (level, 1).toStdString() + "dB" } }));
        text = "Gain " + juce::String (level, 1) + " dB";
    }

    juce::MouseCursor cursor() const override   { return juce::MouseCursor::UpDownResizeCursor; }
    Edges edges() const override                { return Edges::none; }

private:
    int number;
    double original;
};

//==============================================================================
class EraseDrag final : public ArrangementDrag
{
public:
    using ArrangementDrag::ArrangementDrag;

    void pass (const juce::MouseEvent& e) override      { move (e); }

    void move (const juce::MouseEvent& e) override
    {
        const auto hit = hitAt (e);
        if (! hit) return;
        begin ("Delete clips");
        clips.push_back ({ hit.block->clip });
        check (change->update<commands::ClipDelete> ({ clips }));
        text = juce::String (clips.size()) + " deleted";
    }

private:
    std::vector<ClipRef> clips;
};

//==============================================================================
class MarqueeDrag final : public ArrangementDrag
{
public:
    MarqueeDrag (ArrangementCanvas& c, const juce::MouseEvent& e)
        : ArrangementDrag (c), startTime (timeAt (e)), startY (c.toContent (e.getPosition()).y)
    {
        if (e.mods.isCommandDown() || e.mods.isShiftDown()) kept = workspace.selection.clips();
    }

    ~MarqueeDrag() override                     { canvas.setMarquee ({}); }

    void move (const juce::MouseEvent& e) override
    {
        if (! isActive && ! isRealDrag (e)) return;
        isActive = true;

        // Held as time, so that it stays on the same clips while the view scrolls below it.
        const auto end = canvas.toContent (e.getPosition());
        const auto area = juce::Rectangle<int> (juce::Point<int> (juce::roundToInt (canvas.state.axis.toX (startTime)), startY), end);
        canvas.setMarquee (area.withSize (juce::jmax (1, area.getWidth()), juce::jmax (1, area.getHeight())));

        auto clips = canvas.layout.clipsIn (area, canvas.state.axis);
        clips.insert (clips.end(), kept.begin(), kept.end());
        workspace.selection.setClips (std::move (clips));
        text = juce::String (workspace.selection.clips().size()) + " selected";
    }

    void finish() override                      { if (! isActive && kept.empty()) workspace.selection.clear(); }

private:
    Ticks startTime;
    int startY;
    bool isActive = false;
    std::vector<int> kept;
};
}

//==============================================================================
std::unique_ptr<CanvasDrag> makeMoveDrag (ArrangementCanvas& c, int clip, const juce::MouseEvent& e, std::vector<int> selectedBefore)
{
    return std::make_unique<MoveDrag> (c, clip, e, std::move (selectedBefore));
}

std::unique_ptr<CanvasDrag> makeTrimDrag (ArrangementCanvas& c, int clip, bool isEnd)                   { return std::make_unique<TrimDrag> (c, clip, isEnd); }
std::unique_ptr<CanvasDrag> makeFadeDrag (ArrangementCanvas& c, int clip, bool isOut)                   { return std::make_unique<FadeDrag> (c, clip, isOut); }
std::unique_ptr<CanvasDrag> makeGainDrag (ArrangementCanvas& c, int clip)                               { return std::make_unique<GainDrag> (c, clip); }
std::unique_ptr<CanvasDrag> makeEraseDrag (ArrangementCanvas& c)                                        { return std::make_unique<EraseDrag> (c); }
std::unique_ptr<CanvasDrag> makeMarqueeDrag (ArrangementCanvas& c, const juce::MouseEvent& e)           { return std::make_unique<MarqueeDrag> (c, e); }
}
