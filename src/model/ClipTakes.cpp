#include "ClipTakes.h"
#include "SongTime.h"

namespace daw::takes
{
namespace
{
// On the list. Ticks count from the start of the clip, so that moving it changes nothing here.
const juce::Identifier chosenTake { "chosen" }, windowStart { "windowStart" }, windowEnd { "windowEnd" };

// On each take, beside the reading. The settings are a child, which only the takes that don't play need.
const juce::Identifier fileStart { "fileStart" }, lastSecond { "lastSecond" }, fileLength { "fileLength" };
const juce::Identifier followsTempo { "followsTempo" }, speed { "speed" }, reversed { "reversed" };

Ticks ticksIn (const juce::ValueTree& tree, const juce::Identifier& id)     { return (Ticks) (juce::int64) tree[id]; }

juce::ValueTree listOf (const te::WaveAudioClip& clip)      { return clip.state.getChildWithName (ids::takes); }
Ticks startOf (const te::WaveAudioClip& clip)               { return notation::fromBeats (clip.getStartBeat().inBeats()); }
Ticks lengthOf (const te::WaveAudioClip& clip)              { return notation::fromBeats (clip.getEndBeat().inBeats()) - startOf (clip); }

juce::ValueTree toTree (const Take& take, Ticks clipStart)
{
    const auto& r = take.place.reading;
    juce::ValueTree tree (ids::take);
    const auto set = [&] (const juce::Identifier& id, const juce::var& value) { tree.setProperty (id, value, nullptr); };

    set (ids::start, (juce::int64) (take.start - clipStart));
    set (ids::length, (juce::int64) take.place.length);
    set (fileStart, r.offset);
    set (lastSecond, take.place.lastSecond);
    set (fileLength, take.seconds);
    set (ids::fileTempo, r.fileTempo);
    if (r.isTempoAssumed) set (ids::isTempoAssumed, true);
    if (! r.markers.empty()) set (ids::fileBeats, juce::String (printMarkers (r.markers)));
    set (followsTempo, r.followsTempo);
    set (speed, r.speed);
    set (ids::keepsPitch, r.keepsPitch);
    set (ids::pitch, r.pitch);
    set (ids::loops, r.loops);
    set (ids::loopFrom, r.loopFrom);
    set (ids::loopTo, r.loopTo);
    set (reversed, r.reversed);

    if (take.clip.isValid()) tree.appendChild (take.clip.createCopy(), nullptr);
    return tree;
}

Take toTake (const juce::ValueTree& tree, Ticks clipStart)
{
    Take take;
    auto& r = take.place.reading;
    r.offset = tree[fileStart];
    r.fileTempo = tree[ids::fileTempo];
    r.isTempoAssumed = tree[ids::isTempoAssumed];
    if (const auto markers = parseMarkers (tree[ids::fileBeats].toString().toStdString())) r.markers = *markers;
    r.followsTempo = tree[followsTempo];
    r.speed = tree[speed];
    r.keepsPitch = tree[ids::keepsPitch];
    r.pitch = tree[ids::pitch];
    r.loops = tree[ids::loops];
    r.loopFrom = tree[ids::loopFrom];
    r.loopTo = tree[ids::loopTo];
    r.reversed = tree[reversed];

    take.clip = tree.getChildWithName (ids::takeClip);
    take.start = clipStart + ticksIn (tree, ids::start);
    take.seconds = tree[fileLength];
    take.place.length = ticksIn (tree, ids::length);
    take.place.lastSecond = tree[lastSecond];
    take.place.keepsSeconds = ! r.followsTempo && ! r.loops;
    return take;
}

/** What the clip is now, as a take. */
Take playing (const te::WaveAudioClip& clip)
{
    juce::ValueTree settings (ids::takeClip);
    settings.copyPropertiesAndChildrenFrom (clip.state, nullptr);
    settings.removeChild (settings.getChildWithName (ids::takes), nullptr);
    settings.removeProperty (ids::ref, nullptr);
    settings.setProperty (te::IDs::source, audioclips::fileOf (clip).getFullPathName(), nullptr);
    return { settings, startOf (clip), audioclips::placeOf (clip), audioclips::fileSeconds (clip) };
}

audioclips::Timing timingOf (const te::Edit& edit, const Take& t)       { return { edit, t.start, t.place.reading, t.seconds }; }
juce::String fileOf (const Take& take)                                  { return take.clip[te::IDs::source].toString(); }

/** The part between two places in the song, as a clip there plays it. A take can begin before the song. */
audioclips::Place partOf (const te::Edit& edit, const Take& take, Ticks start, Ticks end)
{
    auto part = take.place;
    const auto timing = timingOf (edit, take);
    if (start != take.start) part.reading.offset = timing.secondsAt (start);
    if (end != take.end())   part.lastSecond = timing.secondsAt (end);
    part.length = end - start;
    return part;
}

/** From the first to the last that either of them has of the same recording. */
Take joined (const Take& a, const Take& b)
{
    const auto& first = a.start <= b.start ? a : b;
    const auto& last = a.end() >= b.end() ? a : b;
    Take result = first;
    result.place.length = last.end() - first.start;
    result.place.lastSecond = last.place.lastSecond;
    return result;
}

Window windowOf (const te::WaveAudioClip& clip)
{
    const auto start = startOf (clip), end = start + lengthOf (clip);
    const auto list = listOf (clip);
    if (! list.hasProperty (windowStart)) return { start, end };
    return { std::min (start, start + ticksIn (list, windowStart)), std::max (end, start + ticksIn (list, windowEnd)) };
}

void write (Project& project, te::WaveAudioClip& clip, const std::vector<Take>& list, int chosen, Window window)
{
    auto* undo = &project.undo();
    const auto start = startOf (clip), end = start + lengthOf (clip);
    juce::ValueTree tree (ids::takes);
    tree.setProperty (chosenTake, chosen, nullptr);

    if (window.start < start || window.end > end)
    {
        tree.setProperty (windowStart, (juce::int64) (window.start - start), nullptr);
        tree.setProperty (windowEnd, (juce::int64) (window.end - start), nullptr);
    }

    for (auto& take : list) tree.appendChild (toTree (take, start), nullptr);
    clip.state.removeChild (listOf (clip), undo);
    if (list.size() > 1) clip.state.appendChild (tree, undo);
}
}

//==============================================================================
bool isSameRecording (const te::Edit& edit, const Take& a, const Take& b)
{
    const auto &x = a.place.reading, &y = b.place.reading;
    if (fileOf (a) != fileOf (b) || x.followsTempo != y.followsTempo || x.speed != y.speed || x.fileTempo != y.fileTempo || x.markers != y.markers
         || x.loops != y.loops || x.loopFrom != y.loopFrom || x.loopTo != y.loopTo || x.reversed != y.reversed) return false;

    constexpr double tolerance = 0.002;
    const auto at = std::max (a.start, b.start);
    return std::abs (timingOf (edit, a).secondsAt (at) - timingOf (edit, b).secondsAt (at)) < tolerance;
}

std::vector<Take> all (const te::WaveAudioClip& clip)
{
    auto now = playing (clip);
    const auto list = listOf (clip);
    if (! list.isValid()) return { now };

    std::vector<Take> result;
    for (const auto& tree : list) result.push_back (toTake (tree, startOf (clip)));

    // The clip may show less of its take than there is, and may have been changed since it was chosen.
    auto& chosen = result[(std::size_t) juce::jlimit (0, (int) result.size() - 1, (int) list[chosenTake] - 1)];
    chosen.clip = now.clip;
    if (! isSameRecording (clip.edit, chosen, now)) { chosen = now; return result; }

    const auto whole = joined (chosen, now);
    chosen = now;
    chosen.start = whole.start;
    chosen.place.length = whole.place.length;
    chosen.place.lastSecond = whole.place.lastSecond;
    chosen.place.reading.offset = whole.place.reading.offset;
    return result;
}

void set (Project& project, te::WaveAudioClip& clip, const std::vector<Take>& list, int chosen)
{
    write (project, clip, list, chosen, { startOf (clip), startOf (clip) + lengthOf (clip) });
}

std::vector<juce::File> filesOf (const te::WaveAudioClip& clip)
{
    std::vector<juce::File> files;
    for (auto& take : all (clip)) files.push_back (juce::File (fileOf (take)));
    return files;
}

void setFile (Project& project, te::WaveAudioClip& clip, int number, const juce::File& file)
{
    const auto list = listOf (clip);
    if (! list.isValid() || number == (int) list[chosenTake]) return audioclips::setFile (project, clip, file);

    list.getChild (number - 1).getChildWithName (ids::takeClip).setProperty (te::IDs::source, file.getFullPathName(), &project.undo());
}

//==============================================================================
Choice choiceOf (const Project& project, const clips::Clip& clip)
{
    if (clip.audio != nullptr)
    {
        const auto list = listOf (*clip.audio);
        return list.isValid() ? Choice { (int) list[chosenTake], list.getNumChildren() } : Choice {};
    }

    const auto numbers = patternsOf (project, clip);
    const auto now = std::ranges::find (numbers, Project::numberOf (clip.notes.pattern));
    return { (int) (now - numbers.begin()) + 1, (int) numbers.size() };
}

Window windowOf (const clips::Clip& clip)       { return clip.audio != nullptr ? windowOf (*clip.audio) : Window { clip.start, clip.end() }; }

Status choose (Project& project, const clips::Clip& clip, int number)
{
    const auto choice = choiceOf (project, clip);
    const auto name = Ref { Kind::clip, clip.number }.toString();
    if (number < 1 || number > choice.count) return Error { choice.count == 1 ? name + " has only one take" : name + " has takes 1 to " + std::to_string (choice.count) };
    if (number == choice.chosen) return Ok {};

    if (clip.audio == nullptr)
    {
        patterns::setPattern (project, clip.notes, patterns::find (project, patternsOf (project, clip)[(std::size_t) number - 1]));
        return Ok {};
    }

    auto& before = *clip.audio;
    const auto list = all (before);
    const auto& take = list[(std::size_t) number - 1];
    const auto window = windowOf (before);
    const auto start = std::max (window.start, take.start), end = std::min (window.end, take.end());
    if (end <= start) return Error { "take " + std::to_string (number) + " has nothing in this part of the song" };

    juce::ValueTree state (te::IDs::AUDIOCLIP);
    state.copyPropertiesAndChildrenFrom (take.clip, nullptr);
    te::EditItemID::remapIDs (state, nullptr, project.edit());
    for (auto& id : { ids::ref, te::IDs::name, te::IDs::mute, te::IDs::colour })
    {
        if (before.state.hasProperty (id)) state.setProperty (id, before.state[id], nullptr);
        else                               state.removeProperty (id, nullptr);
    }

    auto* track = before.getClipTrack();
    if (track == nullptr) return Error { name + " is on no track" };
    before.removeFromParent();
    auto* after = dynamic_cast<te::WaveAudioClip*> (track->insertClipWithState (state));
    if (after == nullptr) return Error { "take " + std::to_string (number) + " can't be opened" };

    audioclips::put (*after, start, partOf (project.edit(), take, start, end));
    write (project, *after, list, number, window);
    return Ok {};
}

//==============================================================================
void windowTrimmed (Project& project, te::WaveAudioClip& clip, Ticks startBefore)
{
    auto list = listOf (clip);
    if (! list.isValid()) return;
    auto* undo = &project.undo();
    const auto shift = startBefore - startOf (clip);

    if (shift != 0)
        for (auto take : list) take.setProperty (ids::start, (juce::int64) (ticksIn (take, ids::start) + shift), undo);

    list.removeProperty (windowStart, undo);
    list.removeProperty (windowEnd, undo);
}

Alignment alignmentOf (const te::WaveAudioClip& clip)
{
    Alignment result;
    const auto start = startOf (clip);

    for (const auto& tree : listOf (clip))
    {
        const auto take = toTake (tree, start);
        result.atClipStart.push_back (timingOf (clip.edit, take).secondsAt (start));
    }

    const auto window = windowOf (clip);
    const auto timeOf = [&] (Ticks t) { return songtime::toTime (clip.edit, t).inSeconds(); };
    result.secondsBefore = timeOf (start) - timeOf (window.start);
    result.secondsAfter = timeOf (window.end) - timeOf (start);
    return result;
}

void realign (Project& project, te::WaveAudioClip& clip, const Alignment& before)
{
    const auto clipStart = startOf (clip);
    auto* undo = &project.undo();
    auto list = listOf (clip);
    std::size_t i = 0;

    // The place that the takes share is as long as what plays there.
    if (list.hasProperty (windowStart) && audioclips::placeOf (clip).keepsSeconds)
    {
        const auto ticksFrom = [&] (double seconds) { return songtime::toTicks (clip.edit, songtime::toTime (clip.edit, clipStart) + te::TimeDuration::fromSeconds (seconds)) - clipStart; };
        list.setProperty (windowStart, (juce::int64) ticksFrom (-before.secondsBefore), undo);
        list.setProperty (windowEnd, (juce::int64) ticksFrom (before.secondsAfter), undo);
    }

    for (auto tree : list)
    {
        const double heard = before.atClipStart[i++];
        const auto take = toTake (tree, clipStart);
        if (! take.place.keepsSeconds) continue;

        // One that began before the clip still plays the same moment where the clip starts. Others stay on their beat.
        auto start = take.start;
        if (take.start < clipStart)
        {
            auto reading = take.place.reading;
            reading.offset = heard;
            start = (Ticks) std::llround (audioclips::Timing (clip.edit, clipStart, reading, take.seconds).ticksAt (take.place.reading.offset));
        }

        // Rounding must not creep in when a clip is only moved.
        const auto length = std::max<Ticks> (1, (Ticks) std::llround (audioclips::Timing (clip.edit, start, take.place.reading, take.seconds).ticksAt (take.place.lastSecond)) - start);
        tree.setProperty (ids::start, (juce::int64) (start - clipStart), undo);
        if (std::abs (length - take.place.length) > 1) tree.setProperty (ids::length, (juce::int64) length, undo);
    }
}

//==============================================================================
std::vector<int> patternsOf (const Project& project, const clips::Clip& clip)
{
    const int now = Project::numberOf (clip.notes.pattern);
    std::vector<int> numbers;

    if (! clip.notes.clips.empty())
        for (auto& word : juce::StringArray::fromTokens (clip.notes.clips.front()->state[ids::takePatterns].toString(), false))
            if (const int number = word.getIntValue(); patterns::find (project, number).isValid()) numbers.push_back (number);

    if (std::ranges::find (numbers, now) == numbers.end()) return { now };
    return numbers;
}

void setPatterns (Project& project, const clips::Clip& clip, const std::vector<int>& numbers)
{
    juce::StringArray words;
    for (int n : numbers) words.add (juce::String (n));

    for (auto* part : clip.notes.clips)
    {
        if (numbers.size() > 1) part->state.setProperty (ids::takePatterns, words.joinIntoString (" "), &project.undo());
        else                    part->state.removeProperty (ids::takePatterns, &project.undo());
    }
}
}
