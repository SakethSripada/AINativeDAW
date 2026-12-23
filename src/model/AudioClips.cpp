#include "AudioClips.h"

namespace daw::audioclips
{
namespace
{
double tempoAt (const te::WaveAudioClip& clip)      { return clip.edit.tempoSequence.getBpmAt (clip.getPosition().getStart()); }

/** Rounded up, so that the last samples aren't cut off. */
Ticks ticksFor (double seconds, double secondsPerBeat)
{
    return std::max<Ticks> (1, (Ticks) std::ceil (seconds / secondsPerBeat * (double) notation::ticksPerBeat - 0.5));
}

te::TimePosition timeAt (const te::Edit& edit, Ticks t)     { return edit.tempoSequence.toTime (te::BeatPosition::fromBeats (notation::toBeats (t))); }

Ticks startOf (const te::WaveAudioClip& clip)               { return notation::fromBeats (clip.getStartBeat().inBeats()); }
Ticks lengthOf (const te::WaveAudioClip& clip)              { return notation::fromBeats (clip.getEndBeat().inBeats()) - startOf (clip); }

void setRange (te::WaveAudioClip& clip, Ticks start, Ticks length, double offset, const Reading& r)
{
    const te::TimeRange range { timeAt (clip.edit, start), timeAt (clip.edit, start + length) };
    const double songTempo = clip.edit.tempoSequence.getBpmAt (range.getStart());
    clip.setPosition ({ range, te::TimeDuration::fromSeconds (offset / r.secondsPerBeat (songTempo) * 60.0 / songTempo) });
}

/** Tells the engine how to read the file, without moving the clip. */
void configure (te::WaveAudioClip& clip, const Reading& r)
{
    auto* undo = &clip.edit.getUndoManager();
    const double seconds = fileSeconds (clip);

    // Looping is measured in beats or in time, depending on the rest, so it is set last.
    clip.disableLooping();
    clip.state.setProperty (ids::fileTempo, r.fileTempo, undo);
    if (seconds > 0) clip.getLoopInfo().setNumBeats (seconds * r.fileTempo / 60.0);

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
        if (r.followsTempo) clip.setLoopRangeBeats ({ te::BeatPosition(), te::BeatDuration::fromBeats (clip.getLoopInfo().getNumBeats()) });
        else                clip.setLoopRange ({ te::TimePosition(), te::TimeDuration::fromSeconds (seconds / r.speed) });
    }

    clip.state.setProperty (ids::loops, r.loops, undo);
}
}

Result<FileInfo> examine (te::Engine& engine, const juce::File& file)
{
    const auto name = "'" + file.getFileName().toStdString() + "'";
    if (! file.existsAsFile()) return Error { "there is no file " + file.getFullPathName().toStdString() };

    const te::AudioFile audio (engine, file);
    if (! audio.isValid() || audio.getLength() <= 0) return Error { name + " is not an audio file that can be read" };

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

te::WaveAudioClip* add (Project& project, te::AudioTrack& track, const juce::File& file, const juce::String& name,
                        Ticks start, std::optional<Ticks> length, const Reading& reading)
{
    auto& edit = project.edit();
    const te::ClipPosition oneBeat { { timeAt (edit, start), timeAt (edit, start + notation::ticksPerBeat) }, {} };
    const auto clip = track.insertWaveClip (name, file, oneBeat, false);
    if (clip == nullptr) return nullptr;

    project.assignRef (clip->state, Kind::clip);
    clip->state.setProperty (te::IDs::source, file.getFullPathName(), nullptr);      // which saving makes relative
    clip->setUsesProxy (false);
    clip->setFadeIn ({});                       // the engine's own would soften a drum's attack
    clip->setFadeOut ({});
    configure (*clip, reading);

    const auto secondsPerBeat = reading.secondsPerBeat (tempoAt (*clip));
    const auto rest = ticksFor (fileSeconds (*clip) - reading.offset, secondsPerBeat);
    setRange (*clip, start, reading.loops ? length.value_or (rest) : std::min (rest, length.value_or (rest)), reading.offset, reading);
    if (reading.reversed) clip->setIsReversed (true);
    return clip.get();
}

Reading readingOf (const te::WaveAudioClip& clip)
{
    Reading r;
    r.followsTempo = clip.getAutoTempo();
    r.fileTempo = clip.state.getProperty (ids::fileTempo, r.fileTempo);
    r.speed = clip.getAutoTempo() ? 1.0 : clip.getSpeedRatio();
    r.keepsPitch = clip.state.getProperty (ids::keepsPitch, true);
    r.pitch = clip.getPitchChange();
    if (! r.followsTempo && ! r.keepsPitch && clip.getTimeStretchMode() != te::TimeStretcher::disabled) r.pitch -= 12.0 * std::log2 (r.speed);
    r.loops = clip.state[ids::loops];
    r.reversed = clip.getIsReversed();

    const double tempo = tempoAt (clip);
    r.offset = clip.getPosition().getOffset().inSeconds() * tempo / 60.0 * r.secondsPerBeat (tempo);
    return r;
}

void setReading (Project&, te::WaveAudioClip& clip, const Reading& next)
{
    const auto before = readingOf (clip);
    const auto start = startOf (clip), length = lengthOf (clip);
    const double tempo = tempoAt (clip), secondsPerBeat = next.secondsPerBeat (tempo), total = fileSeconds (clip);
    auto wanted = next;
    configure (clip, next);

    if (total > 0) wanted.offset = next.loops ? std::fmod (next.offset, total) : juce::jlimit (0.0, total * 0.999, next.offset);
    auto newLength = length;

    if (! next.loops)
    {
        const double played = notation::toBeats (length) * before.secondsPerBeat (tempo);
        if (secondsPerBeat != before.secondsPerBeat (tempo)) newLength = ticksFor (played, secondsPerBeat);
        if (total > 0) newLength = std::min (newLength, ticksFor (total - wanted.offset, secondsPerBeat));
    }

    setRange (clip, start, newLength, wanted.offset, next);
}

void setReversed (Project&, te::WaveAudioClip& clip, bool reversed)
{
    auto r = readingOf (clip);
    if (r.reversed == reversed) return;
    const auto start = startOf (clip), length = lengthOf (clip);

    const double total = fileSeconds (clip), played = notation::toBeats (length) * r.secondsPerBeat (tempoAt (clip));
    const double last = r.offset + played;
    r.offset = total <= 0 ? 0 : r.loops ? std::fmod (total - std::fmod (last, total), total) : std::max (0.0, total - last);

    clip.setIsReversed (reversed);
    configure (clip, r);                        // the engine has moved the offset, the end and the loop too
    setRange (clip, start, length, r.offset, r);
}

void setFile (Project& project, te::WaveAudioClip& clip, const juce::File& file)
{
    clip.state.setProperty (te::IDs::source, file.getFullPathName(), &project.undo());
    clip.sourceMediaChanged();
    setReading (project, clip, readingOf (clip));
}

std::pair<Ticks, Ticks> limitsOf (const te::WaveAudioClip& clip)
{
    const auto r = readingOf (clip);
    const double total = fileSeconds (clip), secondsPerBeat = r.secondsPerBeat (tempoAt (clip));
    if (r.loops || total <= 0) return { 0, std::numeric_limits<Ticks>::max() };

    const auto start = startOf (clip);
    return { std::max<Ticks> (0, start - (Ticks) std::floor (r.offset / secondsPerBeat * (double) notation::ticksPerBeat + 0.5)), start + ticksFor (total - r.offset, secondsPerBeat) };
}
}
