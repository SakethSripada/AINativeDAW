#include "SongLoop.h"
#include "Clips.h"
#include "SongTime.h"

namespace daw::songloop
{
namespace
{
constexpr int barsOfEmptySong = 8;
constexpr std::array modeNames { "song", "range", "clip" };

juce::ValueTree header (const Project& p)       { return p.edit().state.getChildWithName (ids::project); }

Range wholeSong (const Project& project)
{
    const auto end = songEnd (project);
    return { 0, end > 0 ? end : project.bars().startOf (barsOfEmptySong + 1) };
}

/** One pass of the clip's notes, the one that has this place in it. */
Range passOf (const clips::Clip& clip, Ticks at)
{
    const auto length = clip.audio != nullptr ? clip.length : (Ticks) (juce::int64) clip.notes.pattern[ids::length];
    if (length <= 0 || length >= clip.length) return { clip.start, clip.end() };
    const auto pass = at > clip.start && at < clip.end() ? (at - clip.start) / length : 0;
    const auto start = clip.start + pass * length;
    return { start, std::min (start + length, clip.end()) };
}
}

Settings read (const Project& project)
{
    const auto tree = header (project);
    Settings s;

    if (! tree.hasProperty (ids::loopMode))
    {
        auto& transport = project.edit().getTransport();
        const auto range = transport.getLoopRange();
        s.isOn = transport.looping;
        s.range = { songtime::toTicks (project.edit(), range.getStart()), songtime::toTicks (project.edit(), range.getEnd()) };
        if (s.range.end > s.range.start) s.mode = LoopMode::range;
        return s;
    }

    const auto mode = std::ranges::find_if (modeNames, [text = tree[ids::loopMode].toString()] (const char* name) { return text == name; });
    if (mode != modeNames.end()) s.mode = (LoopMode) (mode - modeNames.begin());
    s.isOn = tree[ids::loopOn];
    s.range = { (juce::int64) tree[ids::loopStart], (juce::int64) tree[ids::loopEnd] };
    s.clip = tree[ids::loopClip];
    s.at = (juce::int64) tree[ids::loopAt];
    return s;
}

void write (const Project& project, const Settings& s)
{
    auto tree = header (project);
    tree.setProperty (ids::loopMode, modeNames[(std::size_t) s.mode], nullptr);
    tree.setProperty (ids::loopOn, s.isOn, nullptr);
    tree.setProperty (ids::loopStart, (juce::int64) s.range.start, nullptr);
    tree.setProperty (ids::loopEnd, (juce::int64) s.range.end, nullptr);
    tree.setProperty (ids::loopClip, s.clip, nullptr);
    tree.setProperty (ids::loopAt, (juce::int64) s.at, nullptr);
}

Ticks songEnd (const Project& project)
{
    Ticks end = 0;
    for (auto& clip : clips::all (project)) end = std::max (end, clip.end());
    if (end == 0) return 0;

    // A recording that was stopped just after a bar line doesn't make the song a bar longer.
    constexpr Ticks late = notation::ticksPerBeat / 4;
    const auto bars = project.bars();
    return bars.startOf (bars.barAt (std::max<Ticks> (0, end - late - 1)) + 1);
}

LoopMode modeOf (const Project& project, const Settings& s)
{
    const bool isThere = s.mode == LoopMode::range ? s.range.end > s.range.start : s.mode == LoopMode::clip && clips::find (project, s.clip).number != 0;
    return isThere ? s.mode : LoopMode::song;
}

Range rangeOf (const Project& project, const Settings& s)
{
    switch (modeOf (project, s))
    {
        case LoopMode::range:   return s.range;
        case LoopMode::clip:    return passOf (clips::find (project, s.clip), s.at);
        case LoopMode::song:    break;
    }

    return wholeSong (project);
}

std::string describe (const Project& project)
{
    const auto s = read (project);
    if (! s.isOn) return "off";
    const auto mode = modeOf (project, s);
    if (mode == LoopMode::song) return "song";
    if (mode == LoopMode::clip) return Ref { Kind::clip, s.clip }.toString();
    return notation::printPosition (project.toPosition (s.range.start)) + ".." + notation::printPosition (project.toPosition (s.range.end));
}
}
