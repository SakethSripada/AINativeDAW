#include "Heard.h"
#include "model/SongTime.h"

namespace daw::recording
{
Heard::Heard (te::TransportControl& c, const Transport& t) : control (c), transport (t) {}

void Heard::start (Ticks from, bool showsOneRound)
{
    played.clear();
    waves.clear();
    isOneRound = showsOneRound;
    const auto loop = transport.playingLoop();
    first = loop ? loop->start : from;
    last = 0;
    furthest = first;
}

bool Heard::update()
{
    if (! control.isRecording()) return false;
    bool hasChanged = false;
    auto& edit = control.edit;

    if (const auto now = transport.position(); now < last && transport.playingLoop())
    {
        nextRound (transport.playingLoop()->end);
        last = now;
        hasChanged = true;
    }
    else
    {
        last = now;
        furthest = std::max (furthest, now);
    }

    for (auto* input : edit.getAllInputDevices())
        for (auto target : input->getTargets())
        {
            if (! input->isRecording (target)) continue;
            const auto* track = te::findTrackForID (edit, target);
            const int number = track != nullptr ? Project::numberOf (track->state) : 0;
            if (number == 0) continue;

            if (const auto messages = input->getRecordingNotes (target))
            {
                for (juce::MidiMessage m; messages->pop (m);)
                    if (m.isNoteOnOrOff()) { take (number, m); hasChanged = true; }
            }
            else if (! waves.contains (number))
            {
                if (const auto file = input->getRecordingFile (target); file != juce::File())
                    waves[number] = edit.engine.getRecordingThumbnailManager().getThumbnailFor (file);
            }
        }

    return hasChanged;
}

void Heard::take (int track, const juce::MidiMessage& m)
{
    auto& notes = played[track];
    const auto at = songtime::toTicks (control.edit, te::TimePosition::fromSeconds (m.getTimeStamp()));

    for (auto& n : notes)
        if (n.isHeld && n.pitch == m.getNoteNumber()) { n.isHeld = false; n.end = std::max (n.start + 1, at); }

    // Whoever plays the first note a little early means the beginning. Others were played during the clicks before it.
    const auto start = transport.playingLoop() ? first : std::min (first, at + notation::ticksPerBeat / 4);
    if (m.isNoteOn() && at >= start) notes.push_back ({ m.getNoteNumber(), std::max (first, at), std::max (first, at), true });
}

void Heard::nextRound (Ticks end)
{
    furthest = std::max (furthest, end);
    if (isOneRound) return played.clear();
    for (auto& [track, notes] : played)
        for (auto& n : notes) if (std::exchange (n.isHeld, false)) n.end = end;
}

const std::vector<Heard::Note>& Heard::notes (int track) const
{
    static const std::vector<Note> none;
    const auto found = played.find (track);
    return found != played.end() ? found->second : none;
}

/** The engine writes all rounds one after the other, so the latest that has come to this place is looked up. */
std::optional<Heard::Peak> Heard::peak (int track, Ticks from, Ticks to) const
{
    const auto found = waves.find (track);
    if (found == waves.end() || found->second == nullptr) return {};
    const auto& wave = *found->second;
    const auto secondsAt = [&] (Ticks t) { return (songtime::toTime (control.edit, t) - wave.punchInTime).inSeconds(); };
    double start = secondsAt (from);
    const double length = secondsAt (to) - start, total = wave.thumb->getTotalLength();

    if (const auto loop = transport.playingLoop())
        if (const double round = secondsAt (loop->end) - secondsAt (loop->start); round > 0.0 && start < total)
            start += std::floor ((total - start) / round) * round;

    if (start < 0.0 || start + length > total) return {};
    Peak all;
    for (int channel = 0; channel < wave.thumb->getNumChannels(); ++channel)
    {
        Peak p;
        wave.thumb->getApproximateMinMax (start, start + length, channel, p.low, p.high);
        all = { std::min (all.low, p.low), std::max (all.high, p.high) };
    }
    return all;
}
}
