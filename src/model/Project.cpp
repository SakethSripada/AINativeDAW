#include "Project.h"
#include "model/SoloedReturns.h"
#include "SongTime.h"
#include "Clips.h"
#include "PluginOutput.h"
#include "Patterns.h"
#include "Sections.h"

namespace daw
{
namespace
{
std::unique_ptr<te::Edit> required (std::unique_ptr<te::Edit> edit)
{
    jassert (edit != nullptr);
    return edit;
}

/** Parts of a track's own channel rather than devices in its chain. */
bool isPartOfTrack (const te::Plugin& plugin)
{
    return dynamic_cast<const te::VolumeAndPanPlugin*> (&plugin) != nullptr
            || dynamic_cast<const te::LevelMeterPlugin*> (&plugin) != nullptr
            || dynamic_cast<const te::VCAPlugin*> (&plugin) != nullptr
            || dynamic_cast<const te::TextPlugin*> (&plugin) != nullptr
            || dynamic_cast<const te::AuxReturnPlugin*> (&plugin) != nullptr
            || dynamic_cast<const PluginOutput*> (&plugin) != nullptr;
}

juce::Identifier counterFor (Kind kind)     { return "last" + juce::String (std::string (kindName (kind))); }

/** The highest number any object of this kind has, for projects whose counters are missing. */
int highestRef (const juce::ValueTree& tree, Kind kind)
{
    const bool isKind = kind == Kind::track   ? te::TrackList::isTrack (tree)
                      : kind == Kind::pattern ? tree.hasType (ids::pattern)
                      : kind == Kind::section ? tree.hasType (ids::section)
                      : kind == Kind::device  ? tree.hasType (te::IDs::PLUGIN)
                      : kind == Kind::modulator ? tree.hasType (te::IDs::DAW_MODULATOR)
                                              : te::Clip::isClipState (tree);
    int highest = isKind ? Project::numberOf (tree) : 0;

    for (const auto& child : tree)
        highest = std::max (highest, highestRef (child, kind));

    return highest;
}
}

/** Tracktion rebuilds playback when its own objects change, but doesn't know ours. Watching
    the state covers undo and redo as well as commands. */
struct Project::PlaybackUpdater final : juce::ValueTree::Listener
{
    explicit PlaybackUpdater (te::Edit& e) : edit (e), state (e.state)      { state.addListener (this); }

    void valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property) override
    {
        const bool isFollowerSource = property == te::IDs::source && tree.hasType (te::IDs::DAW_MODULATOR);
        const bool isForPluginNotes = property == ids::sensesFingers && tree[te::IDs::type].toString() == te::ExternalPlugin::xmlTypeName;
        if (isForPluginNotes || property == ids::chokedBy || isFeel (property) || isFollowerSource || isNoteData (tree)) edit.restartPlayback();
        else if ((property == te::IDs::solo || property == te::IDs::mute) && solo::concernsReturns (edit, tree)) edit.restartPlayback();
    }

    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree& child) override            { if (isNoteData (child)) edit.restartPlayback(); }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree& child, int) override     { if (isNoteData (child)) edit.restartPlayback(); }

private:
    te::Edit& edit;
    juce::ValueTree state;

    static bool isFeel (const juce::Identifier& p)          { return p == ids::swing || p == ids::swingStep || p == ids::groove; }
    static bool isNoteData (const juce::ValueTree& t)      { return t.hasType (ids::note) || t.hasType (ids::lane) || t.hasType (ids::pattern); }
};

Project::~Project() = default;

Project::Project (std::unique_ptr<te::Edit> edit)
    : content (required (std::move (edit))), noTimedTransactions (*content)
{
    // Undo removes nodes by index, so nodes must not appear on their own part-way through a
    // step. Tracktion makes its scene list from inside the action that adds the first track,
    // which records the two in the wrong order and makes undo delete an unrelated node.
    content->getSceneList();
    content->state.getOrCreateChildWithName (ids::project, nullptr);
    content->state.getOrCreateChildWithName (ids::patterns, nullptr);
    content->state.getOrCreateChildWithName (ids::sections, nullptr);

    // The engine starts its numbers above the highest when it first needs one. If something was deleted
    // before that, new things would get its number, and undo would bring back the old owner beside them.
    (void) content->createNewItemID();

    clipIndex = std::make_unique<ClipIndex> (*content);
    assignMissingRefs();
    undo().clearUndoHistory();
    playbackUpdater = std::make_unique<PlaybackUpdater> (*content);
}

std::unique_ptr<Project> Project::createCopyForChecking() const
{
    te::Edit::Options options { content->engine, content->state.createCopy(), te::ProjectItemID::createNewID (te::ProjectID {}) };
    options.role = te::Edit::forExamining;
    options.editFileRetriever = content->editFileRetriever;
    return std::make_unique<Project> (te::Edit::createEdit (options));
}

void Project::assignMissingRefs()
{
    for (auto* t : tracks())
    {
        if (numberOf (t->state) == 0)
            assignRef (t->state, Kind::track);

        const Ref ref { Kind::track, numberOf (t->state) };

        for (auto* d : devicesOn (ref))
            if (numberOf (d->state) == 0)
                assignRef (d->state, Kind::device);

        for (auto* s : sendsOn (ref))
            if (numberOf (s->state) == 0)
                assignRef (s->state, Kind::device);
    }

    for (auto* d : devicesOn ({ Kind::master }))
        if (numberOf (d->state) == 0)
            assignRef (d->state, Kind::device);

    for (auto* m : modulators())
        if (numberOf (m->state) == 0)
            assignRef (m->state, Kind::modulator);
}

Ref Project::assignRef (juce::ValueTree tree, Kind kind)
{
    // The counters stay out of the undo history, so a number isn't handed out twice.
    auto counters = content->state.getChildWithName (ids::project);
    const auto counter = counterFor (kind);

    if (! counters.hasProperty (counter))
        counters.setProperty (counter, highestRef (content->state, kind), nullptr);

    const int number = (int) counters[counter] + 1;
    counters.setProperty (counter, number, nullptr);
    tree.setProperty (ids::ref, number, nullptr);
    return { kind, number };
}

juce::NamedValueSet Project::refCounters() const
{
    const auto counters = content->state.getChildWithName (ids::project);
    juce::NamedValueSet values;

    // One that hasn't been needed yet is there too, or else setting them back would leave it as it is by then.
    for (auto kind : { Kind::track, Kind::pattern, Kind::clip, Kind::device, Kind::section, Kind::modulator })
        if (const auto name = counterFor (kind); ! values.contains (name))
            values.set (name, counters.hasProperty (name) ? counters[name] : juce::var (highestRef (content->state, kind)));

    return values;
}

void Project::setRefCounters (const juce::NamedValueSet& values)
{
    for (auto& [name, value] : values)
        content->state.getChildWithName (ids::project).setProperty (name, value, nullptr);
}

Result<Ref> Project::find (const std::string& text, std::initializer_list<Kind> kinds) const
{
    if (const auto ref = Ref::parse (text))
    {
        if (exists (*ref))
            return *ref;

        return Error { "there is no " + text };
    }

    std::vector<Ref> matches;
    const juce::String wanted (juce::CharPointer_UTF8 (text.c_str()));

    for (auto* t : tracks())
    {
        const Ref trackRef { Kind::track, numberOf (t->state) };

        if (t->getName().equalsIgnoreCase (wanted))
            matches.push_back (trackRef);

        for (auto* d : devicesOn (trackRef))
            if (d->getName().equalsIgnoreCase (wanted))
                matches.push_back ({ Kind::device, numberOf (d->state) });
    }

    for (const auto& pattern : patterns::all (*this))
        if (pattern[ids::name].toString().equalsIgnoreCase (wanted))
            matches.push_back ({ Kind::pattern, numberOf (pattern) });

    for (const auto& section : sections::all (*this))
        if (juce::String (juce::CharPointer_UTF8 (section.name.c_str())).equalsIgnoreCase (wanted))
            matches.push_back ({ Kind::section, section.number });

    for (auto* m : modulators())
        if (m->getName().equalsIgnoreCase (wanted))
            matches.push_back ({ Kind::modulator, numberOf (m->state) });

    const auto isTrack = [] (Ref r) { return r.kind == Kind::track; };

    if (kinds.size() > 0)
        std::erase_if (matches, [&] (Ref r) { return std::find (kinds.begin(), kinds.end(), r.kind) == kinds.end(); });
    else if (std::any_of (matches.begin(), matches.end(), isTrack))
        std::erase_if (matches, [&] (Ref r) { return ! isTrack (r); });

    if (matches.size() == 1)
        return matches.front();

    if (matches.empty())
        return Error { "nothing is called '" + text + "'" };

    std::string list;
    for (auto& m : matches) list += (list.empty() ? "" : ", ") + m.toString();
    return Error { "'" + text + "' could be any of " + list + "; use one of those" };
}

bool Project::exists (Ref ref) const
{
    switch (ref.kind)
    {
        case Kind::song:
        case Kind::master:  return true;
        case Kind::track:   return track (ref.number) != nullptr;
        case Kind::pattern: return patterns::find (*this, ref.number).isValid();
        case Kind::clip:    return clips::find (*this, ref.number).number != 0;
        case Kind::device:  return device (ref.number) != nullptr;
        case Kind::section: return sections::find (*this, ref.number).has_value();
        case Kind::modulator: return modulator (ref.number) != nullptr;
    }

    return false;
}

std::string Project::nameOf (Ref ref) const
{
    switch (ref.kind)
    {
        case Kind::song:    return content->getName().toStdString();
        case Kind::master:  return "Master";
        case Kind::track:   if (auto* t = track (ref.number)) return t->getName().toStdString(); break;
        case Kind::pattern: return patterns::find (*this, ref.number)[ids::name].toString().toStdString();
        case Kind::device:
            if (auto* send = dynamic_cast<te::AuxSendPlugin*> (device (ref.number))) return "Send to " + nameOf ({ Kind::track, targetOf (*send) });
            if (auto* d = device (ref.number)) return d->getName().toStdString();
            break;

        case Kind::clip:    if (const auto c = clips::find (*this, ref.number); c.number != 0) return clips::nameOf (c); break;
        case Kind::section: if (auto s = sections::find (*this, ref.number)) return s->name; break;
        case Kind::modulator: if (auto* m = modulator (ref.number)) return m->getName().toStdString(); break;
    }

    return {};
}

//==============================================================================
std::vector<te::Track*> Project::tracks() const
{
    std::vector<te::Track*> result;

    for (auto* t : te::getAllTracks (*content))
        if (t->isAudioTrack() || t->isFolderTrack())
            result.push_back (t);

    return result;
}

te::Track* Project::track (int number) const
{
    for (auto* t : tracks())
        if (numberOf (t->state) == number)
            return t;

    return nullptr;
}

bool Project::isGroup (const te::Track& t)      { return t.isFolderTrack(); }
int Project::rootPitch (const te::Track& t)     { return t.state.getProperty (ids::rootPitch, 60); }

std::vector<te::AudioTrack*> Project::channelsOf (te::Track& t)
{
    std::vector<te::AudioTrack*> channels;

    if (auto* audio = dynamic_cast<te::AudioTrack*> (&t))
        channels.push_back (audio);
    else
        for (auto* child : t.getAllAudioSubTracks (true))
            channels.push_back (child);

    return channels;
}

te::VolumeAndPanPlugin* Project::volumeOf (Ref ref) const
{
    if (ref.kind == Kind::master)
        return content->getMasterVolumePlugin().get();

    auto* t = track (ref.number);
    if (auto* audio = dynamic_cast<te::AudioTrack*> (t))   return audio->getVolumePlugin();
    if (auto* folder = dynamic_cast<te::FolderTrack*> (t)) return folder->getVolumePlugin();
    return nullptr;
}

te::PluginList* Project::deviceListOf (Ref ref) const
{
    if (ref.kind == Kind::master)
        return &content->getMasterPluginList();

    auto* t = track (ref.number);
    return t != nullptr ? &t->pluginList : nullptr;
}

std::vector<te::Plugin*> Project::devicesOn (Ref ref) const
{
    std::vector<te::Plugin*> result;

    if (auto* list = deviceListOf (ref))
        for (auto* plugin : *list)
            if (! isPartOfTrack (*plugin) && dynamic_cast<te::AuxSendPlugin*> (plugin) == nullptr)
                result.push_back (plugin);

    return result;
}

std::vector<te::AuxSendPlugin*> Project::sendsOn (Ref ref) const
{
    std::vector<te::AuxSendPlugin*> result;

    if (auto* list = deviceListOf (ref))
        for (auto* plugin : *list)
            if (auto* send = dynamic_cast<te::AuxSendPlugin*> (plugin))
                result.push_back (send);

    return result;
}

te::Plugin* Project::device (int number) const
{
    const auto search = [&] (Ref ref) -> te::Plugin*
    {
        for (auto* s : sendsOn (ref))
            if (numberOf (s->state) == number)
                return s;

        for (auto* d : devicesOn (ref))
            if (numberOf (d->state) == number)
                return d;

        return nullptr;
    };

    if (auto* d = search ({ Kind::master }))
        return d;

    for (auto* t : tracks())
        if (auto* d = search ({ Kind::track, numberOf (t->state) }))
            return d;

    return nullptr;
}

std::vector<te::Modifier*> Project::modulatorsOn (Ref ref) const
{
    auto* owner = ref.kind == Kind::master ? content->getMasterTrack() : track (ref.number);
    auto* list = owner != nullptr ? owner->getModifierList() : nullptr;
    std::vector<te::Modifier*> result;
    if (list != nullptr) for (auto* m : list->getModifiers()) result.push_back (m);
    return result;
}

std::vector<te::Modifier*> Project::modulators() const
{
    auto result = modulatorsOn ({ Kind::master });

    for (auto* t : tracks())
        if (auto* list = t->getModifierList())
            for (auto* m : list->getModifiers()) result.push_back (m);

    return result;
}

te::Modifier* Project::modulator (int number) const
{
    for (auto* m : modulators())
        if (numberOf (m->state) == number) return m;

    return nullptr;
}

te::AutomatableEditItem* Project::parameterOwner (Ref ref) const
{
    if (ref.kind == Kind::device) return device (ref.number);
    if (ref.kind == Kind::modulator) return modulator (ref.number);
    return nullptr;
}

//==============================================================================
notation::BarMap Project::bars() const                                      { return songtime::barsOf (*content); }
notation::Ticks Project::ticksPerBar() const                                { return bars().changes().front().meter.bar(); }
notation::Ticks Project::toTicks (const notation::Position& p) const        { return bars().toTicks (p); }
notation::Position Project::toPosition (notation::Ticks ticks) const        { return bars().toPosition (ticks); }
}
