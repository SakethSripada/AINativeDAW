#include "Placing.h"
#include "base/AudioFileTypes.h"
#include "commands/AudioCommands.h"
#include "commands/WarpCommands.h"
#include "model/MidiFiles.h"
#include "ui/library/Scripts.h"

namespace daw::ui::placing
{
namespace
{
using Role = LibraryItem::Role;
using Shape = Plan::Shape;
using commands::TrackKind;

/** One question about where a thing can go, with all that the answers need. */
struct Planner
{
    const Workspace& w;
    const LibraryItem& item;
    const Place& place;
    const Role role = item.role();
    const TrackItem* track = w.scene.track (place.track);
    const TrackKind kind = track != nullptr ? kindOf (w, track->number) : TrackKind::empty;

    juce::String trackName() const      { return track != nullptr ? track->name : place.track == masterChannel ? juce::String ("Master") : juce::String(); }
    Ticks at() const                    { return place.at >= 0 ? place.at : barAtPlayhead (w); }

    static Plan refuse (const juce::String& why)        { return { "Not here: " + why, {}, {} }; }
    Plan add (const juce::String& words, const juce::String& script, Shape shape) const         { return { words, "Add " + item.name, script, shape }; }
    Plan change (const juce::String& words, const juce::String& script) const                   { return { words, "Change " + trackName() + " to " + item.name, script, Shape::row }; }

    int parentOf (int number) const     { const auto* t = w.scene.track (number); return t != nullptr ? t->parent : 0; }
    int topOf (int number) const        { while (const int parent = parentOf (number)) number = parent; return number; }

    /** Below a row. In a group that isn't Drums the new track joins it. */
    scripts::Spot spotBelow (int number) const
    {
        if (const int parent = parentOf (number); parent != 0 && kindOf (w, parent) != TrackKind::drums) return { number, parent };
        return { topOf (number), 0 };
    }

    /** The Drums that a track stands for: its group, or itself. */
    int drumsOf (int number) const
    {
        const int parent = parentOf (number);
        return parent != 0 && kindOf (w, parent) == TrackKind::drums ? parent : number;
    }

    /** The track that plays a kit in these drums, or 0. */
    int kitIn (int number) const
    {
        const auto& project = w.session.project();
        const auto isKit = [&] (int n) { const auto* t = project.track (n); const auto sound = t != nullptr ? commands::soundOf (project, *t) : std::nullopt; return sound && sound->second == "kit"; };
        if (isKit (number)) return number;
        for (auto& t : w.scene.trackList()) if (t.parent == number && isKit (t.number)) return t.number;
        return 0;
    }

    juce::String soundName (int number) const
    {
        const auto& project = w.session.project();
        const auto* t = project.track (number);
        const auto sound = t != nullptr ? commands::soundOf (project, *t) : std::nullopt;
        return sound ? toJuce (sound->name) : juce::String();
    }

    //==============================================================================
    Plan newTrack (Shape shape, scripts::Spot spot) const
    {
        return add (role == Role::kit ? "New Drums track: " + item.name : "New track: " + item.name, scripts::newTrack (item, spot), shape);
    }

    Plan newTrack() const               { return track != nullptr ? newTrack (Shape::line, spotBelow (track->number)) : newTrack (Shape::line, {}); }

    Plan clipOn (int number) const
    {
        const auto start = at();
        auto plan = number != 0 ? add (item.name + " on " + trackName(), scripts::clip (w, item, number, start), Shape::clip)
                                : add ("New track: " + item.name, scripts::clip (w, item, 0, start, track != nullptr ? spotBelow (track->number) : scripts::Spot()), Shape::clip);
        plan.start = start;
        plan.length = clipLength (w, item, start);
        return plan;
    }

    Plan notesOn (int number) const
    {
        auto plan = add (number != 0 ? item.name + " on " + trackName() : "New tracks for the parts of " + item.name, scripts::notes (w, item, number, at()), Shape::clip);
        plan.start = at();
        plan.length = w.scene.bar();
        return plan;
    }

    Plan intoDrums (int drums) const
    {
        const auto* d = w.scene.track (drums);
        return add ("Adds " + item.name + " to " + (d != nullptr ? d->name : juce::String ("Drums")), scripts::newDrum (item, drums), Shape::row);
    }

    Plan replace() const
    {
        const auto before = soundName (track->number);
        const auto script = scripts::use (w, item, track->number);
        if (before.isEmpty()) return add (item.name + " on " + trackName(), script, Shape::row);
        return change (item.name + " replaces " + before + (kind == TrackKind::drums ? ", hits stay" : ", notes stay"), script);
    }

    Plan effect() const
    {
        const bool isForAll = kind == TrackKind::drums && track->isGroup;
        const auto after = place.where == Place::Where::chain || place.where == Place::Where::device ? std::optional (place.after) : std::nullopt;
        return add ("Adds " + item.name + " to " + (isForAll ? "all of " : "") + trackName(), scripts::addEffect (item, place.track, after), Shape::row);
    }

    //==============================================================================
    Plan kitOnDrums (int drums) const
    {
        const int kit = kitIn (drums);
        if (kit == 0) return newTrack (Shape::line, { topOf (drums), 0 });
        return change (item.name + " replaces " + soundName (kit) + ", hits stay", scripts::use (w, item, kit));
    }

    Plan below() const
    {
        switch (role)
        {
            case Role::effect:      return refuse ("drop an effect on a track");
            case Role::loop:        return clipOn (0);
            case Role::notes:       return notesOn (0);
            case Role::drum:        if (track != nullptr && drumsOf (track->number) != track->number) return intoDrums (drumsOf (track->number)); break;
            case Role::instrument:
            case Role::kit:         break;
        }

        return newTrack();
    }

    Plan onTrack (bool isLane) const
    {
        if (role == Role::effect) return effect();
        const bool takesClips = kind == TrackKind::audio || (kind == TrackKind::empty && ! track->isGroup), isMelodic = kind == TrackKind::melodic || kind == TrackKind::empty;

        if (role == Role::loop)     return clipOn (takesClips ? track->number : 0);
        if (role == Role::notes)    return notesOn (isMelodic && ! track->isGroup ? track->number : 0);

        if (kind == TrackKind::drums)
        {
            if (role == Role::kit)          return kitOnDrums (drumsOf (track->number));
            if (role == Role::instrument)   return newTrack (Shape::line, { topOf (track->number), 0 });
            const bool isOneOfThem = drumsOf (track->number) != track->number && kitIn (track->number) == 0;
            return isOneOfThem && ! isLane ? replace() : intoDrums (drumsOf (track->number));
        }

        if (track->isGroup) return kind == TrackKind::group || kind == TrackKind::empty ? newTrack (Shape::row, { 0, track->number }) : newTrack();
        if (kind == TrackKind::empty && ! (isLane && item.kind == LibraryItem::Kind::audio)) return replace();
        if (item.kind == LibraryItem::Kind::audio && takesClips) return clipOn (track->number);
        return kind == TrackKind::melodic && ! isLane && role != Role::kit ? replace() : newTrack();
    }

    Plan inSteps() const
    {
        if (track != nullptr && kind != TrackKind::drums) return onTrack (false);
        if (place.drums == 0) return below();
        if (role == Role::effect) return track != nullptr ? effect() : refuse ("drop an effect on a drum");
        if (role == Role::kit) return kitOnDrums (place.drums);
        if (role != Role::drum) return refuse (role == Role::instrument ? "drop a single drum" : "drop it on the song");
        return track != nullptr && ! track->isGroup && kitIn (track->number) == 0 ? replace() : intoDrums (place.drums);
    }

    Plan inChain() const
    {
        if (place.where == Place::Where::device)
            if (const auto script = scripts::intoDevice (w, item, place.device))
                return { item.name + " in " + w.scene.device (place.device)->name, "Load " + item.name, *script, Shape::row };

        if (role == Role::effect) return track != nullptr || place.track == masterChannel ? effect() : refuse ("choose a track first");
        return track != nullptr ? onTrack (false) : place.track == masterChannel ? refuse ("only effects go on the master") : below();
    }

    Plan answer() const
    {
        switch (place.where)
        {
            case Place::Where::below:   return below();
            case Place::Where::header:
            case Place::Where::lane:    return track != nullptr ? onTrack (place.where == Place::Where::lane) : below();
            case Place::Where::steps:   return inSteps();
            case Place::Where::chain:
            case Place::Where::device:  break;
        }

        return inChain();
    }
};
}

TrackKind kindOf (const Workspace& w, int number)
{
    const auto* track = w.session.project().track (number);
    return track != nullptr ? commands::kindOf (w.session.project(), *track) : TrackKind::empty;
}

int lastDeviceOn (const Workspace& w, int channel)
{
    const auto& all = w.scene.devicesOn (channel);
    return all.empty() ? 0 : all.back().number;
}

Ticks barAtPlayhead (const Workspace& w)        { return w.scene.bars().snapDown (w.transport.position(), w.scene.bar()); }

int drumsFor (const Workspace& w)
{
    std::vector<int> all;
    for (auto& t : w.scene.trackList()) if (t.parent == 0 && kindOf (w, t.number) == TrackKind::drums) all.push_back (t.number);

    for (int number = w.selection.track(); number > 0; )
    {
        if (std::ranges::count (all, number) > 0) return number;
        const auto* t = w.scene.track (number);
        number = t != nullptr ? t->parent : 0;
    }

    return all.size() == 1 ? all.front() : 0;
}

Plan plan (const Workspace& w, const LibraryItems& all, const Place& place)
{
    LibraryItems items;
    std::ranges::copy_if (all, std::back_inserter (items), [] (auto& item) { return item.problem.isEmpty(); });
    if (items.empty()) return { problemWith (all), {}, {} };
    auto first = Planner { w, items.front(), place }.answer();
    if (! first.isPossible() || items.size() == 1) return first;

    const auto others = juce::String (items.size() - 1) + " more";
    const auto last = scripts::Spot();
    for (std::size_t i = 1; i < items.size(); ++i)
    {
        const auto& item = items[i];
        const auto role = item.role();
        if (role == Role::effect) return Planner::refuse ("drop effects one at a time");
        const int number = (int) i + 1;
        const bool isClip = role == Role::loop || (role == Role::drum && first.shape == Shape::clip);
        first.script << (role == Role::notes ? scripts::notes (w, item, 0, std::max<Ticks> (0, place.at)) : isClip ? scripts::clip (w, item, 0, first.start, last, number) : scripts::newTrack (item, last, number));
    }

    first.words << " and " << others << " on new tracks";
    first.label << " and " << others;
    return first;
}

Drop toDrop (const Plan& p, juce::Rectangle<int> row, juce::Rectangle<int> gap, juce::Rectangle<int> clip)
{
    const bool isLine = p.shape == Shape::line, isClip = p.shape == Shape::clip && ! clip.isEmpty();
    return { p.isPossible() ? isLine ? gap : isClip ? clip : row : juce::Rectangle<int>(), p.words, p.label, p.script, isLine };
}

bool canPlace (const juce::String& path)        { return audiofiles::canOpen (path) || midifiles::isMidiFile (path); }
bool isRecognized (const juce::String& path)    { return canPlace (path) || audiofiles::isOtherAudio (path); }

juce::String problemWith (const LibraryItems& items)
{
    const auto isBad = [] (auto& item) { return item.problem.isNotEmpty(); };
    const auto first = std::ranges::find_if (items, isBad);
    const auto count = (int) std::ranges::count_if (items, isBad);
    if (count == 0) return {};
    if (count == 1) return first->problem;
    return juce::String (count) + " files can't be used. " + first->problem;
}

LibraryItems itemsFrom (const juce::StringArray& paths)
{
    LibraryItems items;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    for (auto& path : paths)
        if (isRecognized (path))
        {
            auto item = LibraryItem::of (juce::File (path));
            const auto name = item.file.getFileName();

            if (! canPlace (path)) item.problem = name + " can't be opened. " + audiofiles::names + " files can.";
            else if (item.kind == LibraryItem::Kind::audio)
            {
                const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (item.file));
                if (reader == nullptr || reader->sampleRate <= 0)   item.problem = name + " is damaged, or isn't really an audio file";
                else if (reader->lengthInSamples <= 0)              item.problem = name + " has no sound in it";
                else if (reader->numChannels > 2)                   item.problem = name + " has more than two channels";
                else item.seconds = (double) reader->lengthInSamples / reader->sampleRate;
            }

            items.push_back (std::move (item));
        }

    return items;
}

Ticks clipLength (const Workspace& w, const LibraryItem& item, Ticks at)
{
    if (item.part.isEmpty())
        if (const auto length = commands::lengthWhenAdded (w.session.project(), item.file, at, item.isSynced ? std::nullopt : item.facts.tempo, item.isSynced)) return *length;

    // Nobody has listened to it yet, so its name has to do.
    const double seconds = item.part.isEmpty() ? item.seconds : item.part.getLength(), song = w.scene.tempoAt (at);
    double tempo = item.facts.tempo.value_or (song);
    if (item.isSynced) tempo *= commands::levelFor (tempo, song);
    return seconds > 0 ? std::max<Ticks> (1, notation::fromBeats (seconds * tempo / 60.0)) : w.scene.bar();
}

int aboveNew (const Workspace& w, int track)
{
    while (const auto* t = w.scene.track (track))
    {
        if (t->parent == 0 || kindOf (w, t->parent) != TrackKind::drums) break;
        track = t->parent;
    }

    return track;
}
}
