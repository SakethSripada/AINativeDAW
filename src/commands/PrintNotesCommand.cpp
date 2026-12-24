#include "PrintNotesCommand.h"
#include "commands/DeviceCommands.h"
#include "commands/NoteRun.h"
#include "commands/Properties.h"
#include "commands/Routing.h"
#include "devices/DevicePlugin.h"
#include "model/Feel.h"
#include "model/Patterns.h"
#include "model/SongTime.h"

namespace daw::commands
{
namespace
{
using notation::Note;
using notation::Ticks;
using Type = dsp::NoteEvent::Type;

constexpr int samplesPerTick = 16;                  // so that rounding to samples can't move a note by a tick

bool isOff (const devices::DevicePlugin& device)
{
    const auto* bypass = device.bypassParameter();
    return bypass != nullptr && bypass->getCurrentExplicitValue() >= 0.5f;
}

std::vector<dsp::NoteEvent> eventsOf (const std::vector<Note>& notes, const notation::Groove& feel, Ticks length)
{
    std::vector<dsp::NoteEvent> events;
    std::int32_t id = 0;

    for (auto& n : notes)
    {
        if (n.mute || n.slide || n.start >= length) continue;
        const auto at = [&] (Ticks time) { return (int) std::llround (std::min ((double) length, feel.played (time)) * samplesPerTick); };
        dsp::NoteEvent on { Type::on, at (n.start), ++id, (float) n.pitch + (float) n.fine * 0.01f, (float) feel.velocity (n.start, n.velocity) / 127.0f, (float) n.pan * 0.01f };
        dsp::NoteEvent off { Type::off, std::max (on.sampleOffset + 1, at (n.start + n.length)), id, on.pitch, (float) n.release / 127.0f };
        events.insert (events.end(), { on, off });
    }

    std::stable_sort (events.begin(), events.end(), [] (auto& a, auto& b) { return a.sampleOffset != b.sampleOffset ? a.sampleOffset < b.sampleOffset : a.type > b.type; });
    return events;
}

/** Swing and grooves are still applied when the result is played, so they are taken out again here. */
std::vector<Note> notesOf (const std::vector<dsp::NoteEvent>& events, const notation::Groove& feel, Ticks length)
{
    std::vector<Note> notes;
    std::map<std::int32_t, std::size_t> open;
    const auto tickAt = [&] (int sample) { return std::clamp<Ticks> (feel.written ((double) sample / samplesPerTick), 0, length); };

    const auto end = [&] (std::size_t index, const dsp::NoteEvent& e)
    {
        notes[index].length = std::max<Ticks> (1, tickAt (e.sampleOffset) - notes[index].start);
        if (e.type == Type::off) notes[index].release = juce::jlimit (0, 127, juce::roundToInt (e.velocity * 127.0f));
    };

    for (auto& e : events)
    {
        if (e.type == Type::on)
        {
            Note n;
            n.start = tickAt (e.sampleOffset);
            n.pitch = juce::jlimit (0, 127, juce::roundToInt (e.pitch));
            n.fine = juce::jlimit (-100, 100, juce::roundToInt ((e.pitch - (float) n.pitch) * 100.0f));
            n.pan = juce::jlimit (-100, 100, juce::roundToInt (e.pan * 100.0f));
            const int loudness = feel.velocity (n.start, 100);
            n.velocity = juce::jlimit (1, 127, juce::roundToInt (e.velocity * 12700.0f / (float) std::max (1, loudness)));
            open[e.noteId] = notes.size();
            notes.push_back (n);
        }
        else if (const auto found = open.find (e.noteId); e.type == Type::off && found != open.end())
        {
            end (found->second, e);
            open.erase (found);
        }
        else if (e.type == Type::allOff)
        {
            for (auto& [id, index] : open) end (index, e);
            open.clear();
        }
    }

    std::erase_if (notes, [=] (auto& n) { return n.start >= length; });
    std::sort (notes.begin(), notes.end());
    return notes;
}
}

Result<Ok> DevicePrintNotes::run (Transaction& t, const Args& a)
{
    const auto* last = dynamic_cast<const devices::DevicePlugin*> (t.project.device (a.device.number));
    if (last == nullptr || ! last->changesNotes()) return Error { Ref (a.device).toString() + (t.project.exists (a.device) ? " is not a note effect" : " doesn't exist") };
    if (isOff (*last)) return Error { Ref (a.device).toString() + " is switched off" };

    const auto channel = channelOf (t.project, *last);
    auto* track = t.project.track (channel.number);
    std::vector<const devices::DevicePlugin*> chain;

    for (auto* plugin : t.project.devicesOn (channel))
    {
        const auto* device = dynamic_cast<const devices::DevicePlugin*> (plugin);
        if (device != nullptr && device->changesNotes() && ! isOff (*device)) chain.push_back (device);
        if (device == last) break;
    }

    auto& edit = t.project.edit();
    const auto tempos = songtime::temposOf (edit);
    dsp::Transport transport { .isPlaying = true };
    devices::setKey (transport, edit);
    bool hasPatterns = false, hasSlides = false;

    for (const auto& tree : edit.state.getChildWithName (ids::patterns))
    {
        auto pattern = tree;
        auto notes = patterns::notesIn (t.project, pattern);
        const auto own = notes.find (channel.number);
        if (own == notes.end() || own->second.empty()) continue;

        const Ticks length = (juce::int64) pattern[ids::length];
        if (length > std::numeric_limits<int>::max() / samplesPerTick) return Error { t.project.nameOf ({ Kind::pattern, Project::numberOf (pattern) }) + " is too long" };

        // Some effects count in seconds, so the tempo matters: the one where the pattern plays first.
        transport.beatsPerMinute = songtime::tempoAt (tempos, patterns::firstUse (t.project, pattern));
        const dsp::Setup setup { transport.beatsPerMinute / 60 * (double) (notation::ticksPerBeat * samplesPerTick), 4096, true };
        std::vector<std::unique_ptr<dsp::Processor>> copies;
        std::vector<dsp::Processor*> effects;
        for (auto* d : chain) copies.push_back (copyForNotes (*d, setup, false));
        for (auto& c : copies) effects.push_back (c.get());

        const auto feel = feelOf (*track, pattern, patterns::ticksPerBar (t.project, pattern));
        auto printed = notesOf (runNoteEffects (effects, eventsOf (own->second, feel, length), setup, transport, (int) length * samplesPerTick), feel, length);

        // Slides aren't notes that an effect plays, and muted notes stay for whoever muted them.
        for (auto& n : own->second)
        {
            hasSlides = hasSlides || n.slide;
            if (n.slide || n.mute) printed.push_back (n);
        }

        std::sort (printed.begin(), printed.end());
        patterns::setNotes (t.project, pattern, channel.number, printed);
        t.changed ({ Kind::pattern, Project::numberOf (pattern) }, "notes");
        hasPatterns = true;
    }

    if (! hasPatterns) return Error { channel.toString() + " has no notes to play through it" };
    if (hasSlides) t.notice ("slides stay where they are and may no longer meet the note they bend");

    std::string switchedOff;

    for (auto* device : chain)
    {
        const Ref ref { Kind::device, Project::numberOf (device->state) };
        const auto active = findProperty (t.project, ref, "active");
        if (! active) return active.error();
        if (auto status = setProperty (t, ref, *active, "off"); ! status) return status.error();
        switchedOff += (switchedOff.empty() ? "" : device == chain.back() ? " and " : ", ") + ref.toString();
        for (auto* p : device->parameters())
            if (p->getCurve().getNumPoints() > 0) { t.notice (ref.toString() + " has automation, which isn't in the notes"); break; }
    }

    t.notice ("the notes have it now, so " + switchedOff + (chain.size() > 1 ? " are" : " is") + " switched off");
    return Ok {};
}

void addPrintNotesCommand (Registry& r)     { r.add<DevicePrintNotes>(); }
}
