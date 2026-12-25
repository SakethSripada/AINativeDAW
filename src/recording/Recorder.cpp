#include "Recorder.h"
#include "model/SongTime.h"

namespace daw::recording
{
namespace
{
/** The notes of every time around the loop, or of the one without a loop. */
std::vector<std::vector<notation::Note>> notesOf (const te::MidiClip& clip)
{
    std::vector<const te::MidiList*> lists;

    if (clip.hasAnyTakes())
    {
        for (int i = 0; auto* list = clip.getTakeSequence (i); ++i) lists.push_back (list);
    }
    else
    {
        lists.push_back (&clip.getSequence());
    }

    const auto clipStart = notation::fromBeats (clip.getContentStartBeat().inBeats());
    std::vector<std::vector<notation::Note>> rounds;

    for (auto* list : lists)
    {
        std::vector<notation::Note> notes;

        for (auto* n : list->getNotes())
        {
            notation::Note note;
            note.start = std::max<Ticks> (0, clipStart + notation::fromBeats (n->getStartBeat().inBeats()));
            note.length = std::max<Ticks> (1, notation::fromBeats (n->getLengthBeats().inBeats()));
            note.pitch = n->getNoteNumber();
            note.velocity = std::clamp (n->getVelocity(), 1, 127);
            notes.push_back (note);
        }

        std::sort (notes.begin(), notes.end());
        if (! notes.empty()) rounds.push_back (std::move (notes));
    }

    return rounds;
}

std::vector<juce::File> filesOf (const te::WaveAudioClip& clip)
{
    // The engine stores paths inside the project's folder relative to it.
    const auto fileIn = [&] (const juce::ValueTree& tree) { return te::SourceFileReference::findFileFromString (clip.edit, tree[te::IDs::source].toString()); };
    std::vector<juce::File> files;
    for (const auto& take : clip.state.getChildWithName (te::IDs::TAKES)) files.push_back (fileIn (take));
    if (files.empty()) files.push_back (fileIn (clip.state));
    return files;
}

/** Where each time around the loop is in the song. The first may have begun in the middle of it, and
    the last was stopped there. None if it was stopped before anything was recorded, as while the clicks
    before it still count. */
std::vector<AudioTake::Round> roundsOf (const te::WaveAudioClip& clip)
{
    const auto shortest = te::TimeDuration::fromSeconds (0.1);
    const auto& edit = clip.edit;
    const auto loop = edit.getTransport().getLoopRange();
    const auto files = filesOf (clip);
    std::vector<AudioTake::Round> rounds;

    for (auto& file : files)
    {
        const auto start = &file == &files.front() ? clip.getPosition().getStart() : loop.getStart();
        const auto length = te::TimeDuration::fromSeconds (te::AudioFile (edit.engine, file).getLength());
        const bool cannotBeRead = length <= te::TimeDuration() && file.existsAsFile() && file.getSize() > 4096;        // which has to be said
        if (length >= shortest || cannotBeRead) rounds.push_back ({ file, std::max<Ticks> (0, songtime::toTicks (edit, start)), songtime::toTicks (edit, start + length) });
    }

    return rounds;
}
}

Recorder::Recorder (commands::Session& s, Transport& t, Inputs& i)
    : session (s), transport (t), inputs (i), control (s.project().edit().getTransport())
{
    control.addListener (this);
}

Recorder::~Recorder()
{
    control.removeListener (this);
}

bool Recorder::isRecording() const          { return control.isRecording(); }

Status Recorder::start (int countInBars)
{
    if (isRecording()) return Ok {};
    if (inputs.armedTracks().empty()) return Error { "no track is ready to record" };
    if (control.edit.engine.getDeviceManager().getDefaultWaveOutDevice() == nullptr) return Error { "recording needs a sound card, which keeps the time" };

    transport.refreshLoop();
    const auto loop = transport.loopRange();
    if (transport.isLooping() && transport.loopMode() != LoopMode::song && songtime::toTime (control.edit, loop.end) - songtime::toTime (control.edit, loop.start) < te::TimeDuration::fromSeconds (0.5))
        return Error { "a loop has to be at least half a second long to record in it" };

    inputs.connect();
    const auto from = transport.position();
    transport.record (countInBars);
    if (! isRecording()) return Error { "recording could not start" };
    sofar.start (from, keepsPasses);
    return Ok {};
}

Result<std::vector<Ref>> Recorder::stop()
{
    if (isRecording())
    {
        const juce::ScopedValueSetter<bool> here (isStopping, true);
        transport.stopAndReturn();
    }

    return keep();
}

void Recorder::discard()
{
    if (isRecording()) control.stop (true, false);
}

Result<std::vector<Ref>> Recorder::keep()
{
    cancelPendingUpdate();
    if (takes.empty()) return std::vector<Ref> {};
    auto made = std::exchange (takes, {});
    made.keepsNotesApart = keepsPasses;
    std::vector<Ref> clips;

    const auto outcome = session.apply ("Record", "user", [&] (commands::Transaction& t) -> Status
    {
        const auto added = add (t, made);
        if (! added) return added.error();
        clips = *added;
        return Ok {};
    });

    if (! outcome) return outcome.error();
    return clips;
}

void Recorder::handleAsyncUpdate()
{
    if (isRecording()) transport.stopAndReturn();           // the engine plays on after a change of the sound card
    auto kept = keep();
    if (onEnded) onEnded (std::move (kept), ending);
}

//==============================================================================
void Recorder::recordingAboutToStop (te::InputDeviceInstance&, te::EditItemID)
{
    session.beginPassingWork();         // what the engine adds next is taken back
}

void Recorder::recordingFinished (te::InputDeviceInstance&, te::EditItemID target, const juce::ReferenceCountedArray<te::Clip>& clips)
{
    auto& edit = control.edit;
    const auto* track = te::findTrackForID (edit, target);
    const int number = track != nullptr ? Project::numberOf (track->state) : 0;
    const auto toTicks = [&] (te::TimePosition t) { return notation::fromBeats (edit.tempoSequence.toBeats (t).inBeats()); };
    std::set<const te::Clip*> seen;             // a clip is listed once for each take

    for (auto* clip : clips)
    {
        if (! seen.insert (clip).second) continue;
        const auto position = clip->getPosition();
        const auto start = std::max<Ticks> (0, toTicks (position.getStart())), end = toTicks (position.getEnd());

        if (const auto* midi = dynamic_cast<const te::MidiClip*> (clip))
        {
            if (auto rounds = notesOf (*midi); ! rounds.empty()) takes.notes.push_back ({ number, start, end, std::move (rounds), control.looping });
        }
        else if (const auto* wave = dynamic_cast<const te::WaveAudioClip*> (clip))
        {
            if (auto rounds = roundsOf (*wave); ! rounds.empty()) takes.audio.push_back ({ number, std::move (rounds) });
        }
    }

    session.endPassingWork();

    // The transport is over first when it ends a recording. Only the sound card takes the inputs away from under it.
    ending = isRecording() ? Ending::soundCard : Ending::transport;
    if (! isStopping) triggerAsyncUpdate();
}
}
