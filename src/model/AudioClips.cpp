#include "AudioClips.h"
#include "SongTime.h"

namespace daw::audioclips
{
namespace
{
constexpr std::array<std::pair<dsp::Material, const char*>, 3> materialNames { { { dsp::Material::drums, "drums" }, { dsp::Material::voice, "voice" }, { dsp::Material::song, "song" } } };

/** Rounded up, so that the last samples aren't cut off. */
Ticks wholeTicks (double ticks)                             { return std::max<Ticks> (1, (Ticks) std::ceil (ticks - 0.5)); }

Ticks startOf (const te::WaveAudioClip& clip)               { return notation::fromBeats (clip.getStartBeat().inBeats()); }
Ticks endOf (const te::WaveAudioClip& clip)                 { return notation::fromBeats (clip.getEndBeat().inBeats()); }

FileBeats beatsHeard (const Reading& r, double total)       { return r.reversed ? r.beats().reversed (total) : r.beats(); }

/** Whether two readings go through the file at the same rate. */
bool isSameRate (const Reading& a, const Reading& b)
{
    if (a.followsTempo != b.followsTempo) return false;
    return a.followsTempo ? a.fileTempo == b.fileTempo && a.markers == b.markers : a.speed == b.speed;
}

void setRange (te::WaveAudioClip& clip, Ticks start, Ticks length, const Reading& r)
{
    const auto range = songtime::toTimeRange (clip.edit, start, length);
    const double total = fileSeconds (clip), from = r.loops ? loopOf (r, total).first : 0.0;        // the engine counts from there
    const auto beats = beatsHeard (r, total);

    clip.setPosition ({ range, r.followsTempo ? songtime::offsetTime (clip.edit, range.getStart(), beats.beatsAt (r.offset) - beats.beatsAt (from))
                                              : te::TimeDuration::fromSeconds ((r.offset - from) / r.speed) });
}

/** Tells the engine how to read the file, without moving the clip. */
void configure (te::WaveAudioClip& clip, const Reading& r)
{
    auto* undo = &clip.edit.getUndoManager();
    const double seconds = fileSeconds (clip);
    const auto beats = beatsHeard (r, seconds);

    // Looping is measured in beats or in time, depending on the rest, so it is set last.
    clip.disableLooping();
    clip.state.setProperty (ids::fileTempo, r.fileTempo, undo);
    const auto set = [&] (const juce::Identifier& id, const juce::var& value, bool isUsual) { if (isUsual) clip.state.removeProperty (id, undo); else clip.state.setProperty (id, value, undo); };
    set (ids::fileBeats, juce::String (printMarkers (r.markers)), r.markers.empty());
    set (ids::isTempoAssumed, true, ! r.isTempoAssumed || r.followsTempo);
    set (ids::loopFrom, r.loopFrom, r.loopFrom <= 0);
    set (ids::loopTo, r.loopTo, r.loopTo <= 0);
    if (seconds > 0) clip.getLoopInfo().setNumBeats (beats.beatsAt (seconds));

    clip.setAutoTempo (r.followsTempo);
    if (! r.followsTempo) clip.setSpeedRatio (r.speed);

    // Without a stretcher the engine changes the pitch along with the speed. With one, for the
    // sake of the pitch setting, the pitch that goes with the speed is added to it.
    const bool isTape = ! r.followsTempo && ! r.keepsPitch;
    const bool stretches = r.pitch != 0 || ! isTape;
    clip.state.setProperty (ids::keepsPitch, r.keepsPitch, undo);
    clip.setTimeStretchMode (stretches ? te::TimeStretcher::defaultMode : te::TimeStretcher::disabled);
    clip.setPitchChange ((float) (stretches && isTape ? r.pitch + 12.0 * std::log2 (r.speed) : r.pitch));

    if (r.loops && seconds > 0)
    {
        const auto [from, to] = loopOf (r, seconds);
        const double first = beats.beatsAt (from);
        if (r.followsTempo) clip.setLoopRangeBeats ({ te::BeatPosition::fromBeats (first), te::BeatDuration::fromBeats (beats.beatsAt (to) - first) });
        else                clip.setLoopRange ({ te::TimePosition::fromSeconds (from / r.speed), te::TimeDuration::fromSeconds ((to - from) / r.speed) });
    }

    clip.state.setProperty (ids::loops, r.loops, undo);
}

/** The offset has to be in the file, and in its loop if it has one. */
Reading withOffset (Reading r, double offset, double total)
{
    if (total <= 0) return r;
    const auto [from, to] = loopOf (r, total);
    r.offset = r.loops ? from + std::fmod (std::fmod (offset - from, to - from) + to - from, to - from) : juce::jlimit (0.0, total * 0.999, offset);
    return r;
}
}

std::pair<double, double> loopOf (const Reading& r, double total)
{
    // Another file can be too short for the part that was chosen.
    const double from = r.loopFrom < total - shortestLoop ? std::max (0.0, r.loopFrom) : 0.0, to = r.loopTo > from ? std::min (r.loopTo, total) : total;
    return r.reversed ? std::pair (total - to, total - from) : std::pair (from, to);
}

//==============================================================================
Timing::Timing (const te::Edit& e, Ticks clipStart, const Reading& r, double fileSeconds)
    : edit (e), reading (r), beats (beatsHeard (r, fileSeconds)), total (fileSeconds), startBeats (notation::toBeats (clipStart))
{
    startSeconds = songtime::toTime (edit, clipStart).inSeconds();
    offset = measure (r.offset);

    if (r.loops && total > 0)
    {
        const auto [from, to] = loopOf (r, total);
        loopStart = measure (from);
        loopLength = measure (to) - loopStart;
    }
}

double Timing::measure (double seconds) const               { return reading.followsTempo ? beats.beatsAt (seconds) : seconds; }
double Timing::secondsOf (double measured) const            { return reading.followsTempo ? beats.secondsAt (measured) : measured; }
double Timing::wrapped (double m) const                     { return loopLength > 0 && m >= loopStart + loopLength ? loopStart + std::fmod (m - loopStart, loopLength) : m; }

double Timing::measuredAt (double songBeats) const
{
    if (reading.followsTempo) return offset + songBeats - startBeats;
    return offset + (edit.tempoSequence.toTime (te::BeatPosition::fromBeats (songBeats)).inSeconds() - startSeconds) * reading.speed;
}

double Timing::secondsAt (Ticks t) const                    { return secondsOf (wrapped (measuredAt (notation::toBeats (t)))); }

double Timing::ticksAt (double seconds) const
{
    const double passed = measure (seconds) - offset;
    const double songBeats = reading.followsTempo ? startBeats + passed
                                                  : edit.tempoSequence.toBeats (te::TimePosition::fromSeconds (startSeconds + passed / reading.speed)).inBeats();
    return songBeats * (double) notation::ticksPerBeat;
}

std::vector<Timing::Line> Timing::lines (Ticks from, Ticks end) const
{
    // Everything bends where the song's tempo changes, the file's does, or a loop starts again.
    std::vector<double> bends { notation::toBeats (from), notation::toBeats (end) };
    const double first = bends[0], last = bends[1];
    const auto add = [&] (double b) { if (b > first && b < last) bends.push_back (b); };

    if (! reading.followsTempo)
        for (auto position = te::createPosition (edit.tempoSequence); position.next();) add (position.getBeats().inBeats());

    const auto addPlace = [&] (double measured)
    {
        const double at = reading.followsTempo ? startBeats + measured - offset
                                               : edit.tempoSequence.toBeats (te::TimePosition::fromSeconds (startSeconds + (measured - offset) / reading.speed)).inBeats();
        add (at);
        return at < last;
    };

    // The first pass counts from the offset; later ones from the start of the loop.
    constexpr int mostPasses = 4000;
    const int passes = loopLength > 0 ? std::min (mostPasses, (int) std::ceil ((measuredAt (last) - loopStart) / loopLength)) : 1;

    for (int pass = 0; pass < passes; ++pass)
    {
        if (pass > 0 && ! addPlace (loopStart + pass * loopLength)) break;
        if (reading.followsTempo)
            for (auto& part : beats.parts())
                if (part.beats > 0 && (loopLength <= 0 || (part.beats > loopStart && part.beats < loopStart + loopLength))) addPlace (part.beats + pass * loopLength);
    }

    return linesBetween (std::move (bends), [this] (double songBeats) { return secondsOf (wrapped (measuredAt (songBeats))); });
}

std::vector<Timing::Line> Timing::wholeFile() const
{
    const double first = ticksAt (0) / (double) notation::ticksPerBeat, last = ticksAt (total) / (double) notation::ticksPerBeat;
    std::vector<double> bends { first, last };
    const auto add = [&] (double b) { if (b > first && b < last) bends.push_back (b); };

    if (reading.followsTempo) for (auto& part : beats.parts()) add (startBeats + part.beats - offset);
    else                      for (auto position = te::createPosition (edit.tempoSequence); position.next();) add (position.getBeats().inBeats());

    return linesBetween (std::move (bends), [this] (double songBeats) { return secondsOf (measuredAt (songBeats)); });
}

std::vector<Timing::Line> Timing::linesBetween (std::vector<double> bends, const std::function<double (double songBeats)>& secondsAtBeat)
{
    std::ranges::sort (bends);
    std::vector<Line> result;

    for (std::size_t i = 0; i + 1 < bends.size(); ++i)
    {
        const double length = bends[i + 1] - bends[i];
        if (length < 1.0e-6) continue;

        // Read inside the line, because its ends can be the end of the loop as well as its start.
        const double a = secondsAtBeat (bends[i] + length * 0.25), b = secondsAtBeat (bends[i] + length * 0.75);
        const double perBeat = (b - a) / (length * 0.5);
        result.push_back ({ notation::fromBeats (bends[i]), a - perBeat * length * 0.25, perBeat / (double) notation::ticksPerBeat });
    }

    return result;
}


Result<FileInfo> examine (te::Engine& engine, const juce::File& file)
{
    const auto name = "'" + file.getFileName().toStdString() + "'";
    if (! file.existsAsFile()) return Error { "there is no file " + file.getFullPathName().toStdString() };

    const te::AudioFile audio (engine, file);
    if (! audio.isValid() || audio.getLength() <= 0) return Error { name + " is not an audio file that can be read" };

    if (audio.getNumChannels() > 2) return Error { name + " has more than two channels" };

    FileInfo info { audio.getLength(), {} };
    const te::LoopInfo loop (engine, file);
    if (loop.isLoopable() && loop.getNumBeats() > 0) info.tempo = loop.getNumBeats() * 60.0 / info.seconds;
    return info;
}

std::vector<te::WaveAudioClip*> all (const Project& project)
{
    std::vector<te::WaveAudioClip*> clips;
    for (auto* track : te::getAudioTracks (project.edit()))
        for (auto* clip : track->getClips())
            if (auto* audio = dynamic_cast<te::WaveAudioClip*> (clip)) clips.push_back (audio);

    return clips;
}

juce::File fileOf (const te::WaveAudioClip& clip)       { return juce::File (clip.state[te::IDs::source].toString()); }
bool isMissing (const te::WaveAudioClip& clip)          { return ! fileOf (clip).existsAsFile(); }
double fileSeconds (const te::WaveAudioClip& clip)      { return clip.getSourceLength().inSeconds(); }

Ticks lengthOf (const te::Edit& edit, Ticks start, const Reading& reading, double total)
{
    return wholeTicks (Timing (edit, start, reading, total).ticksAt (reading.loops ? loopOf (reading, total).second : total) - (double) start);
}

te::WaveAudioClip* add (Project& project, te::AudioTrack& track, const juce::File& file, const juce::String& name,
                        Ticks start, std::optional<Ticks> length, const Reading& reading)
{
    auto& edit = project.edit();
    const te::ClipPosition oneBeat { songtime::toTimeRange (edit, start, notation::ticksPerBeat), {} };
    const auto clip = track.insertWaveClip (name, file, oneBeat, false);
    if (clip == nullptr) return nullptr;

    project.assignRef (clip->state, Kind::clip);
    clip->state.setProperty (te::IDs::source, file.getFullPathName(), nullptr);      // which saving makes relative
    clip->setUsesProxy (false);
    clip->setFadeIn ({});                       // the engine's own would soften a drum's attack
    clip->setFadeOut ({});
    if (reading.reversed) clip->setIsReversed (true);
    configure (*clip, reading);

    const double total = fileSeconds (*clip);
    const auto rest = lengthOf (edit, start, reading, total);
    setRange (*clip, start, reading.loops ? length.value_or (rest) : std::min (rest, length.value_or (rest)), reading);
    return clip.get();
}

Reading readingOf (const te::WaveAudioClip& clip)
{
    Reading r;
    r.followsTempo = clip.getAutoTempo();
    r.fileTempo = clip.state.getProperty (ids::fileTempo, r.fileTempo);
    r.isTempoAssumed = clip.state[ids::isTempoAssumed];
    if (const auto markers = parseMarkers (clip.state[ids::fileBeats].toString().toStdString())) r.markers = *markers;
    r.speed = clip.getAutoTempo() ? 1.0 : clip.getSpeedRatio();
    r.keepsPitch = clip.state.getProperty (ids::keepsPitch, true);
    r.pitch = clip.getPitchChange();
    if (! r.followsTempo && ! r.keepsPitch && clip.getTimeStretchMode() != te::TimeStretcher::disabled) r.pitch -= 12.0 * std::log2 (r.speed);
    r.loops = clip.state[ids::loops];
    r.loopFrom = clip.state[ids::loopFrom];
    r.loopTo = clip.state[ids::loopTo];
    r.reversed = clip.getIsReversed() || clip.state[ids::playsReversedFile];

    const double total = fileSeconds (clip), from = r.loops ? loopOf (r, total).first : 0.0;
    const auto beats = beatsHeard (r, total);
    r.offset = r.followsTempo ? beats.secondsAt (beats.beatsAt (from) + clip.getOffsetInBeats().inBeats())
                              : from + clip.getPosition().getOffset().inSeconds() * r.speed;
    return r;
}

Timing timingOf (const te::WaveAudioClip& clip)             { return Timing (clip.edit, startOf (clip), readingOf (clip), fileSeconds (clip)); }

Place placeOf (const te::WaveAudioClip& clip)
{
    Place p { endOf (clip) - startOf (clip), readingOf (clip) };
    p.keepsSeconds = ! p.reading.followsTempo && ! p.reading.loops;
    if (p.keepsSeconds) p.lastSecond = Timing (clip.edit, startOf (clip), p.reading, fileSeconds (clip)).secondsAt (endOf (clip));
    return p;
}

void put (te::WaveAudioClip& clip, Ticks start, const Place& p)
{
    auto length = p.length;

    if (p.keepsSeconds)
    {
        // Rounding must not creep in when a clip is only moved.
        const Timing there (clip.edit, start, p.reading, fileSeconds (clip));
        const auto wanted = there.ticksAt (p.lastSecond) - (double) start;
        if (std::abs (wanted - (double) length) > 1.0) length = wholeTicks (wanted);
    }

    setRange (clip, start, length, p.reading);
}

void setReading (Project&, te::WaveAudioClip& clip, const Reading& next)
{
    const auto before = readingOf (clip);
    const auto start = startOf (clip), length = endOf (clip) - start;
    const double total = fileSeconds (clip);
    const double played = Timing (clip.edit, start, before, total).secondsAt (start + length) - before.offset;
    configure (clip, next);

    const auto wanted = withOffset (next, next.offset, total);
    auto newLength = length;

    if (! next.loops)
    {
        const Timing timing (clip.edit, start, wanted, total);
        if (! before.loops && ! isSameRate (before, next)) newLength = wholeTicks (timing.ticksAt (wanted.offset + played) - (double) start);
        if (total > 0) newLength = std::min (newLength, wholeTicks (timing.ticksAt (total) - (double) start));
    }

    setRange (clip, start, newLength, wanted);
}

void trim (Project&, te::WaveAudioClip& clip, Ticks start, Ticks end)
{
    const auto [first, last] = limitsOf (clip);
    start = std::max (start, first);
    end = std::max (start + 1, std::min (end, last));

    const auto before = startOf (clip);
    auto reading = readingOf (clip);
    const double total = fileSeconds (clip);

    if (start != before)
    {
        // Before the start of a loop comes its end.
        const Timing timing (clip.edit, before, reading, total);
        auto from = start;
        if (reading.loops && start < before)
            if (const auto once = (Ticks) std::llround (timing.ticksAt (loopOf (reading, total).second) - timing.ticksAt (loopOf (reading, total).first)); once > 0)
                from += ((before - start) / once + 1) * once;
        reading = withOffset (reading, timing.secondsAt (from), total);
    }

    setRange (clip, start, end - start, reading);
}

void setReversed (Project&, te::WaveAudioClip& clip, bool reversed)
{
    auto r = readingOf (clip);
    if (r.reversed == reversed) return;
    const auto start = startOf (clip), length = endOf (clip) - start;
    const double total = fileSeconds (clip), last = Timing (clip.edit, start, r, total).secondsAt (start + length);

    r.reversed = reversed;
    r = withOffset (r, total - last, total);
    clip.setIsReversed (reversed);
    configure (clip, r);                        // the engine has moved the offset, the end and the loop too
    setRange (clip, start, length, r);
}

void setFile (Project& project, te::WaveAudioClip& clip, const juce::File& file)
{
    clip.state.setProperty (te::IDs::source, file.getFullPathName(), &project.undo());
    clip.sourceMediaChanged();
    setReading (project, clip, readingOf (clip));
}

std::pair<double, double> partPlayed (const te::WaveAudioClip& clip)
{
    const auto r = readingOf (clip);
    const double total = fileSeconds (clip);
    if (r.loops) return loopOf (r, total);
    return { r.offset, std::min (total, Timing (clip.edit, startOf (clip), r, total).secondsAt (endOf (clip))) };
}

std::pair<double, double> partToLoop (const te::WaveAudioClip& clip, double beatsPerBar)
{
    const auto r = readingOf (clip);
    const double total = fileSeconds (clip);
    auto [from, to] = partPlayed (clip);

    if (r.followsTempo)
    {
        const auto beats = beatsHeard (r, total);
        const double whole = std::floor (beats.beatsAt (to) - beats.beatsAt (from) + 0.1), length = whole >= beatsPerBar ? std::floor (whole / beatsPerBar) * beatsPerBar : whole;
        if (length >= 1) to = std::min (total, beats.secondsAt (beats.beatsAt (from) + length));
    }

    constexpr double same = 0.005;
    if (to - from < shortestLoop || (from < same && to > total - same)) return {};
    return r.reversed ? std::pair (total - to, total - from) : std::pair (from, to);
}

std::pair<double, double> edgeFades (const te::WaveAudioClip& clip)
{
    // A hit that the clip begins with stays sharp.
    constexpr double in = 0.0007, out = 0.003, same = 0.002;
    const double total = fileSeconds (clip);
    const auto* track = clip.getClipTrack();
    if (total <= 0 || track == nullptr) return {};

    const auto start = startOf (clip), end = endOf (clip);
    const auto r = readingOf (clip);
    const auto placeAt = [] (const te::WaveAudioClip& c, Ticks t) { return Timing (c.edit, startOf (c), readingOf (c), fileSeconds (c)).secondsAt (t); };
    const auto endPlace = [&] (const te::WaveAudioClip& c) { const auto last = endOf (c); const double before = placeAt (c, last - 2); return before + 2 * (placeAt (c, last - 2) - placeAt (c, last - 3)); };
    const double first = placeAt (clip, start), last = endPlace (clip);

    const auto goesOn = [&] (Ticks edge, double place, bool isStart)
    {
        return std::any_of (track->getClips().begin(), track->getClips().end(), [&] (auto* other)
        {
            const auto* wave = dynamic_cast<const te::WaveAudioClip*> (other);
            if (wave == nullptr || wave == &clip || wave->isMuted() != clip.isMuted() || std::abs ((isStart ? endOf (*wave) : startOf (*wave)) - edge) > 1) return false;
            const auto o = readingOf (*wave);
            return fileOf (*wave) == fileOf (clip) && o.reversed == r.reversed && std::abs (o.pitch - r.pitch) < 0.001 && std::abs (wave->getGainDB() - clip.getGainDB()) < 0.01f
                && (isStart ? wave->getFadeOut() : wave->getFadeIn()) <= te::TimeDuration() && std::abs ((isStart ? endPlace (*wave) : placeAt (*wave, edge)) - place) < same;
        });
    };

    return { first > 0.0005 && ! goesOn (start, first, true) ? in : 0.0, last < total - 0.0005 && ! goesOn (end, last, false) ? out : 0.0 };
}

void setPiece (Project& project, te::WaveAudioClip& clip, const juce::File& file, double from, double to)
{
    const auto start = startOf (clip);
    const double total = fileSeconds (clip);
    auto place = placeOf (clip);
    auto& r = place.reading;

    // The beats stay where they are, also where the pins beside the piece are gone.
    if (! r.markers.empty() || r.followsTempo)
    {
        const auto beats = r.beats();
        std::vector<FileBeats::Marker> markers { { 0, beats.numberAt (from) } };
        for (auto& m : r.markers) if (m.seconds > from + 0.01 && m.seconds < to - 0.01) markers.push_back ({ m.seconds - from, m.beat });
        markers.push_back ({ to - from, beats.numberAt (to) });
        r.markers = std::move (markers);
        r.fileTempo = r.beats().tempo();
    }

    if (r.loops)
    {
        r.loopTo = (r.loopTo > 0 ? r.loopTo : total) - from;
        r.loopFrom -= from;
    }

    const double cut = r.reversed ? total - to : from;
    r.offset = std::max (0.0, r.offset - cut);
    place.lastSecond -= cut;
    clip.state.setProperty (te::IDs::source, file.getFullPathName(), &project.undo());
    clip.sourceMediaChanged();
    configure (clip, r);
    put (clip, start, place);
}

std::optional<dsp::Material> materialOf (const te::WaveAudioClip& clip)
{
    const auto text = clip.state[ids::stretch].toString();
    for (auto& [material, name] : materialNames)
        if (text == name) return material;
    return {};
}

void setMaterial (Project& project, te::WaveAudioClip& clip, std::optional<dsp::Material> wanted)
{
    if (! wanted) return clip.state.removeProperty (ids::stretch, &project.undo());
    clip.state.setProperty (ids::stretch, std::ranges::find (materialNames, *wanted, [] (auto& entry) { return entry.first; })->second, &project.undo());
}

std::pair<Ticks, Ticks> limitsOf (const te::WaveAudioClip& clip)
{
    const auto r = readingOf (clip);
    const double total = fileSeconds (clip);
    if (r.loops || total <= 0) return { 0, std::numeric_limits<Ticks>::max() };

    const auto start = startOf (clip);
    const Timing timing (clip.edit, start, r, total);
    return { std::max<Ticks> (0, (Ticks) std::ceil (timing.ticksAt (0) - 0.5)), start + wholeTicks (timing.ticksAt (total) - (double) start) };
}

std::vector<te::tempo::TempoChange> temposOf (const te::WaveAudioClip& clip)
{
    if (! clip.state.hasProperty (ids::fileBeats)) return {};
    const auto beats = beatsHeard (readingOf (clip), fileSeconds (clip));
    std::vector<te::tempo::TempoChange> tempos;
    for (auto& part : beats.parts()) tempos.push_back ({ te::BeatPosition::fromBeats (part.beats), part.tempo, 1.0f });
    return tempos;
}
}
