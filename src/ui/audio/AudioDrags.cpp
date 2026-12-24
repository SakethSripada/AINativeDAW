#include "AudioDrags.h"
#include "commands/AudioEditCommands.h"
#include "commands/ClipCommands.h"
#include "ui/support/TimeText.h"

namespace daw::ui
{
namespace
{
using Edges = CanvasDrag::Edges;
constexpr double attackReach = 8.0;                             // pixels

/** What these drags have in common: the canvas, its clip, and the open gesture. */
class AudioDrag : public CanvasDrag
{
public:
    explicit AudioDrag (AudioCanvas& c) : canvas (c), state (c.state), original (*c.state.item()), reading (c.state.reading) {}
    ~AudioDrag() override                       { change.reset(); canvas.keep = AudioState::Keep::song; }

    void finish() override                      { if (change) change->commit(); }
    juce::String describe() const override      { return text; }
    juce::MouseCursor cursor() const override   { return juce::MouseCursor::LeftRightResizeCursor; }
    Edges edges() const override                { return Edges::sideways; }

protected:
    AudioCanvas& canvas;
    AudioState& state;
    const ClipItem original;
    const daw::audioclips::Reading reading;     // before the drag
    std::optional<ProjectDrag> change;
    juce::String text;

    ClipRef ref() const                                         { return { original.number }; }
    double placeAt (const juce::MouseEvent& e) const            { return state.axis.origin + e.position.x * state.axis.ticksPerPixel; }
    void begin (const char* label)                              { if (! change) change.emplace (state.workspace, label); }
    juce::String barAt (Ticks place) const                      { return barText (state.workspace.scene, std::max<Ticks> (0, place + state.base)); }

    template <class Outcome>
    bool check (const Outcome& outcome)
    {
        if (! outcome) state.workspace.report (outcome.error());
        return (bool) outcome;
    }

    void set (const char* property, const juce::String& value)
    {
        check (change->update ({ { { Kind::clip, original.number }, property, value.toStdString() } }));
    }
};

//==============================================================================
class PinDrag final : public AudioDrag
{
public:
    PinDrag (AudioCanvas& c, double at, const juce::MouseEvent& e) : AudioDrag (c), seconds (at), isSliding (e.mods.isShiftDown())
    {
        grabbed = placeAt (e) - state.placeOf (seconds);
        beat = counted.beats().numberAt (seconds);
        isPinned = std::ranges::any_of (reading.markers, [&] (auto& m) { return std::abs (m.seconds - seconds) < 0.002; });
        layout = state.file;
        layoutBase = state.base;
    }

    void move (const juce::MouseEvent& e) override
    {
        if (! change && ! isRealDrag (e)) return;
        if (isSliding && isPinned) slide (e); else stretch (e);
    }

private:
    const double seconds;
    const bool isSliding;
    const std::pair<double, double> part = state.part();
    bool isPinned = false;
    const daw::audioclips::Reading counted = state.counted();   // the numbers of its beats
    double grabbed = 0, beat = 1, last = -1;
    std::vector<daw::audioclips::Timing::Line> layout;          // before the drag, as sliding looks for a place in it
    Ticks layoutBase = 0;

    /** Neighbors can't be passed, and between two the tempo has to be one that pins can have. */
    double limited (double wanted) const
    {
        constexpr double slowest = 10.5 / 60.0, fastest = 950.0 / 60.0;          // beats per second, a little within what is allowed
        const auto beats = counted.beats();
        const double first = std::max (part.first, counted.offset), end = part.second;
        double low = -1.0e9, high = 1.0e9;
        const auto keepFrom = [&] (double at, double number)
        {
            const double away = seconds - at;
            low = std::max (low, number + away * (away > 0 ? slowest : fastest));
            high = std::min (high, number + away * (away > 0 ? fastest : slowest));
        };

        for (auto& m : counted.markers) if (std::abs (m.seconds - seconds) > 0.002) keepFrom (m.seconds, m.beat);

        // Where there is no pin on a side yet, the start or the end of the clip gets one.
        if (first < seconds - 0.002 && std::ranges::none_of (counted.markers, [&] (auto& m) { return m.seconds < seconds - 0.002; })) keepFrom (first, beats.numberAt (first));
        if (end > seconds + 0.002 && std::ranges::none_of (counted.markers, [&] (auto& m) { return m.seconds > seconds + 0.002; }))   keepFrom (end, beats.numberAt (end));
        return low < high ? std::clamp (wanted, low, high) : beat;
    }

    double beatAt (Ticks place) const
    {
        const auto& r = reading.isTempoAssumed ? counted : state.reading;
        return r.beats().numberAt (r.offset) + (double) (place + state.base - state.item()->start) / (double) notation::ticksPerBeat;
    }

    void stretch (const juce::MouseEvent& e)
    {
        const auto place = state.snapped (placeAt (e) - grabbed, e.mods);
        const double wanted = limited (std::round (beatAt (place) * 1.0e4) / 1.0e4);
        if (std::exchange (last, wanted) == wanted) return;
        begin ("Move a beat");
        if (check (change->update<commands::AudioPin> ({ ref(), seconds, wanted, true }))) text = "On bar " + barAt (place);
    }

    /** Along the sound as it lay before the drag, from attack to attack. */
    void slide (const juce::MouseEvent& e)
    {
        const double at = placeAt (e) - grabbed + (double) layoutBase;
        const auto line = std::prev (std::upper_bound (layout.begin() + 1, layout.end(), at, [] (double t, auto& l) { return t < (double) l.at; }));
        double wanted = line->seconds + (at - (double) line->at) * line->perTick;
        if (! e.mods.isAltDown())
            if (const auto attack = state.attackNear (wanted, attackReach)) wanted = *attack;

        auto markers = reading.markers;
        for (auto& m : markers)
            if (std::abs (m.seconds - seconds) < 0.002) m.seconds = std::clamp (wanted, 0.0, state.total);
        const auto isRising = [&] { return std::ranges::adjacent_find (markers, [] (auto& a, auto& b) { return b.seconds < a.seconds + 0.005; }) == markers.end(); };
        if (! isRising() || std::exchange (last, wanted) == wanted) return;
        begin ("Move a pin");
        set ("warp", juce::String (printMarkers (markers)));
        text = "Pin at " + juce::String (wanted, 2) + " s";
    }
};

//==============================================================================
class EdgeDrag final : public AudioDrag
{
public:
    EdgeDrag (AudioCanvas& c, bool end, const juce::MouseEvent& e) : AudioDrag (c), isEnd (end)
    {
        const auto [from, to] = state.part();
        grabbed = placeAt (e) - state.placeOf (isEnd ? to : from);
        first = from;
        last = to;
        if (reading.loops) canvas.keep = AudioState::Keep::sound;       // the clip stays, and another part of its file moves there
    }

    void move (const juce::MouseEvent& e) override
    {
        if (! change && ! isRealDrag (e)) return;
        const auto place = cutPlace (state, e.position.x - grabbed / state.axis.ticksPerPixel, e.mods);
        if (reading.loops) moveLoop ((double) place); else trim (place);
    }

private:
    const bool isEnd;
    double grabbed = 0, first = 0, last = 0;

    void trim (Ticks place)
    {
        const auto least = notation::ticksPerBeat / 16;
        auto to = place + state.base;
        to = isEnd ? std::max (to, original.start + least) : std::clamp<Ticks> (to, 0, original.end() - least);
        begin (isEnd ? "Set clip end" : "Set clip start");
        commands::ClipTrim::Args args { ref(), {}, {} };
        (isEnd ? args.end : args.start) = state.workspace.session.project().toPosition (to);
        check (change->update<commands::ClipTrim> (args));
        if (const auto* now = state.item()) to = isEnd ? now->end() : now->start;
        text = (isEnd ? "Ends at bar " : "Starts at bar ") + barText (state.workspace.scene, to);
    }

    void moveLoop (double place)
    {
        constexpr double least = daw::audioclips::shortestLoop;
        const double to = std::round ((isEnd ? std::clamp (state.secondsAt (place), first + least, state.total) : std::clamp (state.secondsAt (place), 0.0, last - least)) * 1.0e4) / 1.0e4;
        begin (isEnd ? "Set loop end" : "Set loop start");

        // In the file as it is, which a reversed clip reads from the other end.
        const bool isFrom = isEnd == reading.reversed;
        const double inFile = reading.reversed ? state.total - to : to;
        std::vector<commands::Session::PropertyValue> values { { { Kind::clip, original.number }, isFrom ? "loopFrom" : "loopTo", std::to_string (inFile) + "s" } };
        if (! isEnd) values.push_back ({ { Kind::clip, original.number }, "offset", std::to_string (to) + "s" });
        check (change->update (values));
        text = "Loop, " + juce::String (isEnd ? to - first : last - to, 2) + " s";
    }
};

//==============================================================================
class FadeDrag final : public AudioDrag
{
public:
    FadeDrag (AudioCanvas& c, bool out, const juce::MouseEvent& e) : AudioDrag (c), isOut (out), grabbed (placeAt (e) - c.fadePlace (out)) {}

    void move (const juce::MouseEvent& e) override
    {
        if (! change && ! isRealDrag (e)) return;
        const auto& audio = *original.audio;
        const auto place = (Ticks) std::llround (placeAt (e) - grabbed) + state.base;
        const auto fade = juce::jlimit<Ticks> (0, original.length - (isOut ? audio.fadeIn : audio.fadeOut), isOut ? original.end() - place : place - original.start);
        const auto& edit = state.workspace.session.project().edit();
        const auto secondsAt = [&] (Ticks t) { return daw::songtime::toTime (edit, t).inSeconds(); };
        const int ms = juce::roundToInt (1000.0 * (isOut ? secondsAt (original.end()) - secondsAt (original.end() - fade) : secondsAt (original.start + fade) - secondsAt (original.start)));
        begin (isOut ? "Fade out" : "Fade in");
        set (isOut ? "fadeOut" : "fadeIn", juce::String (ms) + "ms");
        text = (isOut ? "Fade out " : "Fade in ") + juce::String (ms) + " ms";
    }

private:
    const bool isOut;
    const double grabbed;
};

/** Up makes a fade louder on its way, and down quieter. */
class FadeCurveDrag final : public AudioDrag
{
public:
    FadeCurveDrag (AudioCanvas& c, bool out) : AudioDrag (c), isOut (out) {}

    void move (const juce::MouseEvent& e) override
    {
        if (! change && ! isRealDrag (e)) return;
        const float up = e.mouseDownPosition.y - e.position.y;
        const auto [curve, name] = up > 10 ? std::pair ("round", "Round fade") : up < -10 ? std::pair ("hollow", "Hollow fade") : std::pair ("linear", "Straight fade");
        begin ("Bend a fade");
        set (isOut ? "fadeOutCurve" : "fadeInCurve", curve);
        text = name;
    }

    juce::MouseCursor cursor() const override   { return juce::MouseCursor::UpDownResizeCursor; }
    Edges edges() const override                { return Edges::none; }

private:
    const bool isOut;
};

class GainDrag final : public AudioDrag
{
public:
    explicit GainDrag (AudioCanvas& c) : AudioDrag (c), before (juce::Decibels::gainToDecibels (original.audio->gain, -60.0f)) {}

    void move (const juce::MouseEvent& e) override
    {
        if (! change && ! isRealDrag (e)) return;
        const double perPixel = e.mods.isShiftDown() ? 0.05 : 0.25;
        const double level = juce::jlimit (-60.0, 24.0, std::round ((before + (e.mouseDownPosition.y - e.position.y) * perPixel) * 10.0) / 10.0);
        begin ("Set clip gain");
        set ("gain", juce::String (level, 1) + "dB");
        text = "Gain " + decibelText (level) + " dB";
    }

    juce::MouseCursor cursor() const override   { return juce::MouseCursor::UpDownResizeCursor; }
    Edges edges() const override                { return Edges::none; }

private:
    const double before;
};

class CutDrag final : public AudioDrag
{
public:
    using AudioDrag::AudioDrag;

    void move (const juce::MouseEvent& e) override
    {
        const auto cut = songTime (state, (double) cutPlace (state, e.position.x, e.mods));
        if (change && cut == last) return;
        begin ("Cut clip");
        last = cut;

        // Outside of what is played there is nothing to cut, which isn't worth a message.
        (void) change->update<commands::ClipSplit> ({ ref(), state.workspace.session.project().toPosition (cut) });
        text = "Cut at bar " + barText (state.workspace.scene, cut);
    }

    juce::MouseCursor cursor() const override   { return juce::MouseCursor::IBeamCursor; }

private:
    Ticks last = -1;
};

class LookDrag final : public CanvasDrag
{
public:
    LookDrag (AudioCanvas& c, const juce::MouseEvent& e) : canvas (c), pan (c.timeline.makePanDrag (e)), place (c.state.axis.origin + e.position.x * c.state.axis.ticksPerPixel) {}

    void move (const juce::MouseEvent& e) override
    {
        isScrolling = isScrolling || isRealDrag (e);
        if (isScrolling) pan->move (e);
    }

    void finish() override                      { if (! isScrolling) canvas.state.workspace.transport.setPosition (songTime (canvas.state, place)); }
    juce::MouseCursor cursor() const override   { return isScrolling ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor; }
    Edges edges() const override                { return Edges::none; }

private:
    AudioCanvas& canvas;
    std::unique_ptr<CanvasDrag> pan;
    const double place;
    bool isScrolling = false;
};
}

Ticks cutPlace (const AudioState& state, double x, juce::ModifierKeys mods)
{
    const double place = state.axis.origin + x * state.axis.ticksPerPixel;
    if (! mods.isAltDown())
        if (const auto attack = state.attackNear (state.secondsAt (place), attackReach)) return (Ticks) std::llround (state.placeOf (*attack));
    return state.snapped (place, mods);
}

Ticks songTime (const AudioState& state, double place)          { return std::max<Ticks> (0, (Ticks) std::llround (place) + state.base); }

std::unique_ptr<CanvasDrag> makePinDrag (AudioCanvas& c, double seconds, const juce::MouseEvent& e)     { return std::make_unique<PinDrag> (c, seconds, e); }
std::unique_ptr<CanvasDrag> makeEdgeDrag (AudioCanvas& c, bool isEnd, const juce::MouseEvent& e)        { return std::make_unique<EdgeDrag> (c, isEnd, e); }
std::unique_ptr<CanvasDrag> makeClipFadeDrag (AudioCanvas& c, bool isOut, const juce::MouseEvent& e)    { return std::make_unique<FadeDrag> (c, isOut, e); }
std::unique_ptr<CanvasDrag> makeFadeCurveDrag (AudioCanvas& c, bool isOut)                              { return std::make_unique<FadeCurveDrag> (c, isOut); }
std::unique_ptr<CanvasDrag> makeClipGainDrag (AudioCanvas& c)                                           { return std::make_unique<GainDrag> (c); }
std::unique_ptr<CanvasDrag> makeCutDrag (AudioCanvas& c)                                                { return std::make_unique<CutDrag> (c); }
std::unique_ptr<CanvasDrag> makeLookDrag (AudioCanvas& c, const juce::MouseEvent& e)                    { return std::make_unique<LookDrag> (c, e); }
}
