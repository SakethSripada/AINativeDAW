#include "MidiFiles.h"
#include "model/Patterns.h"
#include "model/SongTime.h"
#include <map>

namespace daw::midifiles
{
namespace
{
using notation::Note;
using juce::MidiMessage;

/** The application's own ticks, so that nothing is rounded on the way out. */
constexpr int fileTicksPerBeat = (int) notation::ticksPerBeat;

constexpr juce::int64 largestFile = 16 * 1024 * 1024;

juce::String toJuce (const std::string& s)      { return juce::String (juce::CharPointer_UTF8 (s.c_str())); }

Track trackOf (const juce::String& name, std::vector<Note> notes)
{
    std::sort (notes.begin(), notes.end());
    return { name.toStdString(), std::move (notes) };
}

/** A file can't say which of two notes on one key ends, so the first one ends where the second starts. */
std::vector<Note> withoutOverlaps (std::vector<Note> notes)
{
    std::map<int, Note*> last;

    for (auto& n : notes)
    {
        if (auto*& before = last[n.pitch]; before != nullptr) before->length = std::min (before->length, n.start - before->start);
        last[n.pitch] = &n;
    }

    std::erase_if (notes, [] (auto& n) { return n.length <= 0; });
    return notes;
}

/** For every time only what counts there, and what counts before the first one in a file. */
template <typename Change>
void tidy (std::vector<Change>& changes)
{
    if (! changes.empty() && changes.front().at > 0) changes.insert (changes.begin(), Change {});
    std::vector<Change> kept;

    for (auto& c : changes)
    {
        if (! kept.empty() && kept.back().at == c.at) kept.pop_back();
        kept.push_back (c);
    }

    changes = std::move (kept);
}

/** Files know only tempos that stay until the next one. A glide becomes sixteenths that each last as
    long as they do here. */
std::vector<TempoChange> steps (const te::Edit& edit)
{
    constexpr Ticks sixteenth = notation::ticksPerBeat / 4;
    const auto tempos = songtime::temposOf (edit);
    std::vector<TempoChange> result;

    for (std::size_t i = 0; i < tempos.size(); ++i)
    {
        if (! tempos[i].glides) { result.push_back ({ tempos[i].at, tempos[i].bpm }); continue; }

        for (Ticks at = tempos[i].at, next; at < tempos[i + 1].at; at = next)
        {
            next = std::min (at + sixteenth, tempos[i + 1].at);
            result.push_back ({ at, notation::toBeats (next - at) * 60.0 / (songtime::toTime (edit, next) - songtime::toTime (edit, at)).inSeconds() });
        }
    }

    return result;
}

void readTempos (const juce::MidiFile& file, Content& content, const std::function<Ticks (double)>& toTicks)
{
    juce::MidiMessageSequence events;
    file.findAllTempoEvents (events);

    // The file has whole microseconds for each beat, which makes 140.00014 of 140.
    for (auto* e : events)
        content.tempos.push_back ({ toTicks (e->message.getTimeStamp()), std::round (60000.0 / juce::jmax (0.001, e->message.getTempoSecondsPerQuarterNote())) * 0.001 });

    events.clear();
    file.findAllTimeSigEvents (events);

    for (auto* e : events)
    {
        int top = 4, bottom = 4;
        e->message.getTimeSignatureInfo (top, bottom);
        content.meters.push_back ({ toTicks (e->message.getTimeStamp()), top, bottom });
    }

    tidy (content.tempos);
    tidy (content.meters);
}
}

bool isMidiFile (const juce::File& file)        { return file.hasFileExtension ("mid;midi;smf"); }

Result<Content> read (const juce::File& file)
{
    if (! file.existsAsFile()) return Error { "there is no file " + file.getFullPathName().toStdString() };
    if (file.getSize() > largestFile) return Error { file.getFileName().toStdString() + " is too large for a MIDI file" };

    juce::MidiFile midi;
    juce::FileInputStream stream (file);
    if (stream.failedToOpen() || ! midi.readFrom (stream)) return Error { file.getFileName().toStdString() + " is not a MIDI file" };
    if (midi.getTimeFormat() <= 0) return Error { file.getFileName().toStdString() + " counts film frames instead of beats, which can't be read" };

    const double perTick = (double) notation::ticksPerBeat / midi.getTimeFormat();
    const auto toTicks = [=] (double time) { return std::max<Ticks> (0, std::llround (time * perTick)); };
    Content content;
    readTempos (midi, content, toTicks);

    for (int i = 0; i < midi.getNumTracks(); ++i)
    {
        juce::MidiMessageSequence sequence (*midi.getTrack (i));
        sequence.updateMatchedPairs();
        juce::String name;
        std::map<int, std::vector<Note>> channels;

        for (auto* e : sequence)
        {
            if (e->message.isTrackNameEvent() && name.isEmpty()) name = e->message.getTextFromTextMetaEvent().trim();
            if (! e->message.isNoteOn()) continue;

            Note n;
            n.start = toTicks (e->message.getTimeStamp());
            n.length = e->noteOffObject != nullptr ? std::max<Ticks> (1, toTicks (e->noteOffObject->message.getTimeStamp()) - n.start) : notation::ticksPerBeat;
            n.pitch = e->message.getNoteNumber();
            n.velocity = juce::jmax (1, (int) e->message.getVelocity());
            channels[e->message.getChannel()].push_back (n);
            content.length = std::max (content.length, n.start + n.length);
        }

        if (name.isEmpty()) name = file.getFileNameWithoutExtension();
        for (auto& [channel, notes] : channels)
            content.tracks.push_back (trackOf (channels.size() > 1 ? name + " " + juce::String (channel) : name, std::move (notes)));
    }

    if (content.tracks.empty()) return Error { file.getFileName().toStdString() + " has no notes" };
    return content;
}

Status write (const juce::File& file, const Content& content)
{
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote (fileTicksPerBeat);

    juce::MidiMessageSequence song;
    for (auto& t : content.tempos) song.addEvent (MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / t.beatsPerMinute)), (double) t.at);
    for (auto& m : content.meters) song.addEvent (MidiMessage::timeSignatureMetaEvent (m.top, m.bottom), (double) m.at);

    // Tempo and meter may still change after the last note, and nothing is read behind the end of a track.
    song.addEvent (MidiMessage::endOfTrack(), std::max ((double) content.length, song.getEndTime()));
    midi.addTrack (song);
    int channel = 0;

    for (auto& track : content.tracks)
    {
        juce::MidiMessageSequence sequence;
        sequence.addEvent (MidiMessage::textMetaEvent (3, toJuce (track.name)));

        for (auto& n : withoutOverlaps (track.notes))
        {
            sequence.addEvent (MidiMessage::noteOn (channel + 1, n.pitch, (juce::uint8) n.velocity), (double) n.start);
            sequence.addEvent (MidiMessage::noteOff (channel + 1, n.pitch, (juce::uint8) n.release), (double) (n.start + n.length));
        }

        sequence.addEvent (MidiMessage::endOfTrack(), (double) content.length);
        midi.addTrack (sequence);

        // The tenth is for drum kits, where other programs would play a melody on drums.
        channel = (channel + 1) % 16;
        if (channel == 9) ++channel;
    }

    // Written beside the old file first, so that a full disk doesn't cost it.
    juce::TemporaryFile temporary (file);
    const auto failed = Error { "can't write " + file.getFullPathName().toStdString() };

    {
        juce::FileOutputStream stream (temporary.getFile());
        if (stream.failedToOpen() || ! midi.writeTo (stream)) return failed;
        stream.flush();
        if (stream.getStatus().failed()) return failed;
    }

    return temporary.overwriteTargetFileWithTemporary() ? Status (Ok {}) : Status (failed);
}

//==============================================================================
Content contentOf (const Project& project, bool isPlayed)
{
    Content content;
    content.tempos = steps (project.edit());
    const auto bars = project.bars();
    for (auto& c : bars.changes()) content.meters.push_back ({ c.start, c.meter.top, c.meter.bottom });

    for (auto* track : te::getAudioTracks (project.edit()))
    {
        std::vector<Note> notes;

        for (auto& n : isPlayed ? patterns::notesOn (*track) : patterns::writtenNotesOn (*track))
        {
            Note note;
            note.start = n.start;
            note.length = std::max<Ticks> (1, n.end - n.start);
            note.pitch = n.pitch;
            note.velocity = n.velocity;
            notes.push_back (note);
            content.length = std::max (content.length, n.end);
        }

        if (! notes.empty()) content.tracks.push_back (trackOf (track->getName(), std::move (notes)));
    }

    return content;
}

Content contentOf (const Project& project, const juce::ValueTree& pattern, Ticks where)
{
    Content content;
    const auto meter = project.bars().at (where).meter;
    content.tempos.push_back ({ 0, songtime::tempoAt (project.edit(), where) });
    content.meters.push_back ({ 0, meter.top, meter.bottom });
    content.length = (juce::int64) pattern[ids::length];

    for (auto& [channel, list] : patterns::notesIn (project, pattern))
    {
        auto notes = list;
        std::erase_if (notes, [&] (auto& n) { return n.mute || n.slide || n.start >= content.length; });
        for (auto& n : notes) n.length = std::min (n.length, content.length - n.start);
        if (! notes.empty()) content.tracks.push_back (trackOf (toJuce (project.nameOf ({ Kind::track, channel })), std::move (notes)));
    }

    return content;
}
}
