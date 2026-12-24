#include "Transport.h"
#include <tracktion_graph/tracktion_graph.h>

// The loop, and the end of the song.

namespace daw
{
using notation::Ticks;

/** Many things ask for the loop at every frame, and finding the end of a long song takes a while. */
void Transport::readLoop()
{
    const auto settings = songloop::read (project);
    own = { settings.isOn, songloop::rangeOf (project, settings) };
    songEnd = songloop::songEnd (project);
}

bool Transport::isLooping() const                   { return wantedLoop().isOn; }
LoopMode Transport::loopMode() const                { return songloop::modeOf (project, songloop::read (project)); }
int Transport::loopedClip() const                   { return songloop::read (project).clip; }
Transport::Range Transport::chosenRange() const     { return songloop::read (project).range; }
Transport::Range Transport::loopRange() const       { return wantedLoop().range; }

std::optional<Transport::Range> Transport::playingLoop() const
{
    if (! control.looping) return {};
    const auto range = control.getLoopRange();
    return Range { toTicks (range.getStart()), toTicks (range.getEnd()) };
}

//==============================================================================
void Transport::change (const songloop::Settings& settings)
{
    songloop::write (project, settings);
    borrowed.reset();
    readLoop();
}

void Transport::setLooping (bool on)
{
    auto settings = songloop::read (project);
    settings.isOn = on;
    change (settings);
    applyLoop();
}

void Transport::setLoopMode (LoopMode mode)
{
    auto settings = songloop::read (project);
    settings.mode = mode;
    settings.isOn = true;
    settings.at = position();
    change (settings);
    applyLoop();
}

void Transport::setLoopRange (Range range)
{
    auto settings = songloop::read (project);
    settings.mode = LoopMode::range;
    settings.range = { range.start, std::max (range.start, range.end) };
    change (settings);
    applyLoop();
}

void Transport::setLoopedClip (int number, When when)
{
    auto settings = songloop::read (project);
    settings.mode = LoopMode::clip;
    settings.clip = number;
    settings.at = position();
    if (when == When::now) settings.isOn = true;
    change (settings);
    if (when == When::now) applyLoop(); else refreshLoop();
}

void Transport::borrowLoop (std::optional<Range> range)
{
    borrowed = range ? Loop { true, *range } : Loop { false, loopRange() };
    applyLoop();
    startTimerHz (updatesPerSecond);
}

void Transport::refreshLoop()
{
    readLoop();

    const auto wanted = wantedLoop();
    const auto now = toTicks (playhead());
    const bool wouldJump = isPlaying() && wanted.isOn && (now < wanted.range.start || now >= wanted.range.end);
    if (wouldJump) isLoopWaiting = true; else applyLoop();
}

//==============================================================================
te::TimePosition Transport::playhead() const
{
    if (isPlaying())
        if (auto* context = control.getCurrentPlaybackContext()) return context->getPosition();

    return control.getPosition();
}

/** The engine ends a recording when the loop is turned on or off, and splits it by the loop it has at the end. */
void Transport::applyLoop()
{
    isLoopWaiting = control.isRecording();
    if (isLoopWaiting) return;

    const auto wanted = wantedLoop();
    setEngineLoop (wanted.isOn, { toTime (wanted.range.start), toTime (wanted.range.end) });
}

/** The engine would tell its playhead of a new loop a little later, when an end may have passed. */
void Transport::setEngineLoop (bool isOn, te::TimeRange range)
{
    if (control.getLoopRange() != range) control.setLoopRange (range);
    if (control.looping != isOn) control.looping = isOn;

    if (auto* context = control.getCurrentPlaybackContext(); context != nullptr && isPlaying())
        if (auto* head = context->getNodePlayHead()) head->setLoopRange (isOn, te::toSamples (range, context->getSampleRate()));
}

/** A loop that starts elsewhere takes over when the round ends. The engine can jump at an exact
    time, but not from the end of its loop, so shortly before that the old loop is turned off. */
void Transport::takeLoopWhenReady()
{
    const auto lead = te::TimeDuration::fromSeconds (0.3);
    const auto wanted = wantedLoop();
    const te::TimeRange range { toTime (wanted.range.start), toTime (wanted.range.end) }, before = control.getLoopRange();
    const auto now = playhead();
    if (! wanted.isOn || range.contains (now)) return applyLoop();

    if (control.looping)
    {
        if (range.getStart() == before.getStart() || before.getEnd() - now > lead) return;
        setEngineLoop (false, before);
        control.getCurrentPlaybackContext()->postPosition (range.getStart(), before.getEnd());
    }
    else if (now > before.getEnd() + lead)
    {
        applyLoop();                            // the jump didn't happen
    }
    else if (before.getEnd() - now > lead)
    {
        setEngineLoop (true, before);           // the playhead was moved back meanwhile
    }
}

/** Ends playback behind the last clip. Echoes and reverbs are let fade first. */
void Transport::stopAfterSong()
{
    constexpr float silence = -60.0f;
    constexpr double silentFor = 0.3, longest = 30.0;

    const double end = toTime (songEnd).inSeconds(), now = playhead().inSeconds();
    auto* context = control.getCurrentPlaybackContext();
    const auto level = take (fadeMeter, context != nullptr ? &context->masterLevels : nullptr);
    if (now < end || std::max (level.left, level.right) > silence) soundUntil = std::max (now, end);
    if (now < end || (now < soundUntil + silentFor && now < end + longest)) return;

    stopAndReturn();
}

void Transport::update()
{
    if (! isPlaying())
    {
        stopTimer();
        borrowed.reset();
        return applyLoop();
    }

    if (control.isRecording()) return;
    if (isLoopWaiting) takeLoopWhenReady();
    else if (! borrowed && ! control.looping && stopsAtSongEnd) stopAfterSong();
}
}
