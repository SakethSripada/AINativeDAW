#include "StretchedClips.h"
#include "model/AudioClips.h"
#include "model/SongTime.h"
#include <set>

namespace daw
{
namespace
{
using audioclips::Ticks;

struct Plan { audio::StretchOrder order; StretchedClips::Kept kept; };

/** Every place inside a clip where the tempo of the song changes. */
std::vector<Ticks> tempoChanges (const te::Edit& edit, Ticks start, Ticks end)
{
    std::vector<Ticks> places;
    for (auto position = te::createPosition (edit.tempoSequence); position.next();)
        if (const auto at = notation::fromBeats (position.getBeats().inBeats()); at > start && at < end) places.push_back (at);
    return places;
}

/** The whole way as it is played. For a clip in which the tempo changes, so that it is different everywhere. */
Plan asPlayed (const te::WaveAudioClip& clip, const audioclips::Timing& timing, Ticks start, Ticks end, const std::vector<Ticks>& changes)
{
    Plan plan;
    const auto secondsAt = [&] (Ticks t) { return songtime::toTime (clip.edit, t).inSeconds(); };
    const double first = secondsAt (start);
    const auto lines = timing.lines (start, end);
    auto change = changes.begin();

    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        const auto stop = i + 1 < lines.size() ? lines[i + 1].at : end;

        for (auto from = lines[i].at; from < stop;)
        {
            while (change != changes.end() && *change <= from) ++change;
            const auto to = change != changes.end() ? std::min (*change, stop) : stop;
            const double at = secondsAt (from), length = secondsAt (to) - at;
            if (length > 0) plan.order.lines.push_back ({ at - first, lines[i].seconds + (double) (from - lines[i].at) * lines[i].perTick, (double) (to - from) * lines[i].perTick / length });
            from = to;
        }
    }

    plan.order.length = secondsAt (end) - first;
    return plan;
}

/** A piece of the file that is large enough to move and trim the clip in it. */
Plan aroundIt (const audioclips::Reading& r, const audioclips::Timing& timing, Ticks start, Ticks end, double songTempo, double total)
{
    constexpr double piece = 16, margin = 0.5;          // seconds
    const auto beats = r.reversed ? r.beats().reversed (total) : r.beats();
    double from = total, to = 0;

    const auto lines = timing.lines (start, end);
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        from = std::min (from, lines[i].seconds);
        to = std::max (to, lines[i].seconds + (double) ((i + 1 < lines.size() ? lines[i + 1].at : end) - lines[i].at) * lines[i].perTick);
    }

    const auto [loopFrom, loopTo] = audioclips::loopOf (r, total);
    if (r.loops) { from = std::min (from, loopFrom); to = std::max (to, loopTo); }
    from = juce::jlimit (0.0, total, std::floor ((from - margin) / piece) * piece);
    to = juce::jlimit (from, total, std::ceil ((to + margin) / piece) * piece);

    const auto placeOf = [&] (double seconds) { return r.followsTempo ? (beats.beatsAt (seconds) - beats.beatsAt (from)) * 60.0 / songTempo : (seconds - from) / r.speed; };
    Plan plan;
    plan.order.length = placeOf (to);

    if (! r.followsTempo) plan.order.lines.push_back ({ 0, from, r.speed });
    else
        for (std::size_t i = 0; i < beats.parts().size(); ++i)
        {
            const auto& part = beats.parts()[i];
            const double partEnd = i + 1 < beats.parts().size() ? beats.parts()[i + 1].seconds : total;
            if (partEnd > from && part.seconds < to) plan.order.lines.push_back ({ placeOf (std::max (from, part.seconds)), std::max (from, part.seconds), songTempo / part.tempo });
        }

    const double loopStart = r.loops ? placeOf (loopFrom) : 0.0;
    plan.kept.offset = te::TimeDuration::fromSeconds (placeOf (r.offset) - loopStart);
    if (r.loops) plan.kept.loop = { te::TimePosition::fromSeconds (loopStart), te::TimePosition::fromSeconds (placeOf (loopTo)) };
    return plan;
}

/** Nothing for a clip that a stretcher has no part in. */
std::optional<Plan> planFor (te::WaveAudioClip& clip)
{
    const auto source = audioclips::fileOf (clip);
    const double total = audioclips::fileSeconds (clip);
    if (total <= 0 || clip.getTimeStretchMode() == te::TimeStretcher::disabled || clip.getWaveInfo().numChannels > dsp::Recording::maxChannels) return {};

    const auto r = audioclips::readingOf (clip);
    const auto start = notation::fromBeats (clip.getStartBeat().inBeats()), end = notation::fromBeats (clip.getEndBeat().inBeats());
    if (end <= start) return {};

    const auto changes = r.followsTempo ? tempoChanges (clip.edit, start, end) : std::vector<Ticks>();
    const auto timing = audioclips::timingOf (clip);
    auto plan = changes.empty() ? aroundIt (r, timing, start, end, songtime::tempoAt (clip.edit, start), total) : asPlayed (clip, timing, start, end, changes);
    plan.order.semitones = clip.getPitchChange();

    if (plan.order.lines.empty()) return {};

    // One that sounds the way its file does plays that, bit for bit.
    const auto isUnchanged = [] (auto& line) { return std::abs (line.speed - 1) < 1.0e-6; };
    if (changes.empty() && plan.order.semitones == 0 && std::ranges::all_of (plan.order.lines, isUnchanged))
    {
        const auto [loopFrom, loopTo] = audioclips::loopOf (r, total);
        plan.kept.file = clip.getPlaybackFile().getFile();
        plan.kept.offset = te::TimeDuration::fromSeconds (r.offset - (r.loops ? loopFrom : 0.0));
        if (r.loops) plan.kept.loop = { te::TimePosition::fromSeconds (loopFrom), te::TimePosition::fromSeconds (loopTo) };
        return plan;
    }

    plan.order.source = source;
    plan.order.material = audioclips::materialOf (clip);
    plan.order.isReversed = clip.getIsReversed();
    return plan;
}

/** Deletes what hasn't been used for longest until the rest fits. */
void tidy (const juce::File& folder)
{
    auto files = folder.findChildFiles (juce::File::findFiles, false, "*.wav");
    std::sort (files.begin(), files.end(), [] (auto& a, auto& b) { return a.getLastAccessTime() > b.getLastAccessTime(); });
    juce::int64 total = 0;
    for (auto& file : files)
        if ((total += file.getSize()) > StretchedClips::mostBytes) file.deleteFile();
}
}

StretchedClips::~StretchedClips()
{
    *isAlive = false;
    for (auto& [key, job] : jobs) *job.isCanceled = true;
    if (pool != nullptr) pool->removeAllJobs (true, -1);
}

std::optional<StretchedClips::Kept> StretchedClips::find (te::WaveAudioClip& clip, bool isForRendering)
{
    auto plan = planFor (clip);
    if (! plan) return {};
    if (plan->kept.file != juce::File()) return plan->kept.file.existsAsFile() ? std::optional (plan->kept) : std::nullopt;
    const auto file = fileFor (plan->order);

    if (file.existsAsFile())
    {
        file.setLastAccessTime (juce::Time::getCurrentTime());
        plan->kept.file = file;
        return plan->kept;
    }

    if (isForRendering) return {};

    const auto key = plan->order.key();
    const auto waits = [&] (auto& w) { return w.clip == clip.itemID && w.edit.get() == &clip.edit; };
    const auto known = jobs.find (key);
    if (known != jobs.end() && std::ranges::any_of (known->second.waiting, waits)) return {};

    // While a knob turns, only the last of many values is worth the work.
    std::erase_if (jobs, [&] (auto& entry)
    {
        auto& job = entry.second;
        if (entry.first == key || std::erase_if (job.waiting, waits) == 0 || ! job.waiting.empty()) return false;
        *job.isCanceled = true;
        return true;
    });

    if (known != jobs.end()) { known->second.waiting.push_back ({ te::Edit::WeakRef (&clip.edit), clip.itemID }); return {}; }
    auto& job = jobs[key];
    job.waiting.push_back ({ te::Edit::WeakRef (&clip.edit), clip.itemID });

    if (pool == nullptr) pool = std::make_unique<juce::ThreadPool> (juce::ThreadPoolOptions().withNumberOfThreads (2).withThreadName ("Stretching").withDesiredThreadPriority (juce::Thread::Priority::low));
    pool->addJob ([this, key, order = plan->order, file, isCanceled = job.isCanceled, alive = isAlive]
    {
        for (int i = 0; i < 25 && ! *isCanceled; ++i) juce::Thread::sleep (10);
        if (*isCanceled || ! audio::writeStretched (order, file, *isCanceled)) return;
        tidy (folder);
        juce::MessageManager::callAsync ([this, key, alive] { if (*alive) finished (key); });
    });

    return {};
}

/** Every project with a clip that waited for the file plays it from now on. */
void StretchedClips::finished (const juce::String& key)
{
    const auto job = jobs.extract (key);
    if (job.empty()) return;
    std::set<te::Edit*> edits;
    for (auto& w : job.mapped().waiting) if (auto* edit = dynamic_cast<te::Edit*> (w.edit.get())) edits.insert (edit);
    for (auto* edit : edits) edit->restartPlayback();
}

void StretchedClips::prepare (const te::Edit& edit, const std::atomic<bool>& isCanceled) const
{
    std::map<juce::String, audio::StretchOrder> missing;

    for (auto* track : te::getAudioTracks (edit))
        for (auto* clip : track->getClips())
            if (auto* wave = dynamic_cast<te::WaveAudioClip*> (clip))
                if (const auto plan = planFor (*wave); plan && plan->kept.file == juce::File() && ! fileFor (plan->order).existsAsFile()) missing.emplace (plan->order.key(), plan->order);

    // What can't be made is stretched while it is rendered.
    for (auto& [key, order] : missing)
        if (! isCanceled) (void) audio::writeStretched (order, fileFor (order), isCanceled);
}
}
