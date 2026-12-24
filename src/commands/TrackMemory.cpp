#include "TrackMemory.h"
#include "devices/DevicePlugin.h"

namespace daw::commands
{
namespace
{
/** What makes a node the same one in two copies: its id, or what it connects, or its place among those of its type. */
juce::String identityOf (const juce::ValueTree& node)
{
    const auto type = node.getType().toString();
    if (node.hasProperty (te::IDs::id)) return type + " " + node[te::IDs::id].toString();
    if (node.hasProperty (te::IDs::paramID)) return type + " " + node[te::IDs::paramID].toString() + " " + node[te::IDs::source].toString();
    int place = 0;
    const auto parent = node.getParent();
    for (int i = parent.indexOf (node); --i >= 0;) place += parent.getChild (i).hasType (node.getType()) ? 1 : 0;
    return type + " #" + juce::String (place);
}

juce::ValueTree findIn (const juce::ValueTree& parent, const juce::String& identity)
{
    for (auto child : parent) if (identityOf (child) == identity) return child;
    return {};
}

juce::StringArray identitiesIn (const juce::ValueTree& parent)
{
    juce::StringArray all;
    for (const auto& child : parent) all.add (identityOf (child));
    return all;
}

juce::ValueTree findTrack (const juce::ValueTree& parent, int number)
{
    for (auto child : parent)
        if (te::TrackList::isTrack (child))
        {
            if (Project::numberOf (child) == number) return child;
            if (auto inside = findTrack (child, number); inside.isValid()) return inside;
        }

    return {};
}

std::optional<Ref> refOf (const juce::ValueTree& node)
{
    const int number = Project::numberOf (node);
    if (number == 0) return {};
    if (te::TrackList::isTrack (node))      return Ref { Kind::track, number };
    if (node.hasType (te::IDs::PLUGIN))     return Ref { Kind::device, number };
    if (te::Clip::isClipState (node))       return Ref { Kind::clip, number };
    return Ref { Kind::modulator, number };
}

void collect (const juce::ValueTree& node, std::vector<juce::ValueTree>& all)
{
    all.push_back (node);
    for (const auto& child : node) collect (child, all);
}

/** Sets one moment back where it differs from another, one node at a time. */
struct SettingBack
{
    Transaction* transaction = nullptr;                 // null in a copy that has no history
    const std::vector<juce::ValueTree>& parts;

    juce::UndoManager* undo() const                     { return transaction != nullptr ? &transaction->project.undo() : nullptr; }

    /** What is missing comes first and what is too much goes last. The engine drops a connection to a modulator that
        isn't there, also when this is undone, so modulators are the first to come and the last to go. */
    void run (juce::ValueTree live, const juce::ValueTree& before, const juce::ValueTree& until)
    {
        addMissing (live, before, until);
        settle (live, before, until);
    }

private:
    static bool isModulatorList (const juce::ValueTree& node)       { return node.hasType (te::IDs::MODIFIERS); }

    /** For each node that was there at both times and has changed. */
    template <class Visit>
    static void forEachChanged (const juce::ValueTree& live, const juce::ValueTree& before, const juce::ValueTree& until, bool areModulatorsFirst, Visit&& visit)
    {
        for (const bool isFirst : { true, false })
            for (const auto& child : before)
            {
                if ((isModulatorList (child) == areModulatorsFirst) != isFirst) continue;
                const auto identity = identityOf (child);
                const auto now = findIn (live, identity), later = findIn (until, identity);
                if (now.isValid() && later.isValid() && ! child.isEquivalentTo (later)) visit (now, child, later);
            }
    }

    void addMissing (juce::ValueTree live, const juce::ValueTree& before, const juce::ValueTree& until)
    {
        forEachChanged (live, before, until, true, [&] (auto& now, auto& old, auto& later) { if (isModulatorList (old)) addMissing (now, old, later); });

        for (int i = 0; i < before.getNumChildren(); ++i)
            if (const auto identity = identityOf (before.getChild (i)); ! findIn (until, identity).isValid() && ! findIn (live, identity).isValid()) add (live, before, i);

        forEachChanged (live, before, until, true, [&] (auto& now, auto& old, auto& later) { if (! isModulatorList (old)) addMissing (now, old, later); });
    }

    void settle (juce::ValueTree live, const juce::ValueTree& before, const juce::ValueTree& until)
    {
        setProperties (live, before, until);
        const auto old = identitiesIn (before), changed = identitiesIn (until);
        juce::StringArray extra;
        for (auto& identity : changed) if (! old.contains (identity)) extra.add (identity);

        // From the end, because taking one away moves the places of those behind it.
        for (int i = extra.size(); --i >= 0;) remove (live, findIn (live, extra[i]));
        forEachChanged (live, before, until, false, [&] (auto& now, auto& was, auto& later) { settle (now, was, later); });
        putInOrder (live, old, changed);
    }

    /** Changes are told of the object that a node belongs to. */
    void tell (juce::ValueTree node, const juce::Identifier& property, const juce::var& from, const juce::var& to) const
    {
        for (; transaction != nullptr && node.isValid(); node = node.getParent())
            if (const auto ref = refOf (node))
                return transaction->changed (*ref, property.toString().toStdString(), from.toString().toStdString(), to.toString().toStdString());
    }

    void setProperties (juce::ValueTree live, const juce::ValueTree& before, const juce::ValueTree& until) const
    {
        juce::Array<juce::Identifier> names;
        for (auto& node : { before, until })
            for (int i = 0; i < node.getNumProperties(); ++i) names.addIfNotAlreadyThere (node.getPropertyName (i));

        for (auto& name : names)
        {
            if (before.hasProperty (name) == until.hasProperty (name) && before[name] == until[name]) continue;
            const auto now = live[name];

            if (setParameterOf (live, name, before))    {}
            else if (before.hasProperty (name))         live.setProperty (name, before[name], undo());
            else                                        live.removeProperty (name, undo());

            tell (live, name, now, before[name]);
        }
    }

    /** The values of our own devices follow the parameter, and undo knows them only through it. */
    bool setParameterOf (const juce::ValueTree& values, const juce::Identifier& name, const juce::ValueTree& before) const
    {
        if (transaction == nullptr) return false;
        const auto* device = dynamic_cast<devices::DevicePlugin*> (transaction->project.device (Project::numberOf (values.getParent())));
        if (device == nullptr || ! values.getParent().hasType (te::IDs::PLUGIN)) return false;

        for (auto* p : device->parameters())
            if (p->paramID == name.toString())
            {
                setParameter (*transaction, *p, before.getProperty (name, p->info.defaultValue));
                return true;
            }

        return false;
    }

    void remove (juce::ValueTree parent, const juce::ValueTree& child) const
    {
        if (! child.isValid()) return;
        const auto ref = transaction != nullptr ? refOf (child) : std::nullopt;
        if (ref) transaction->removed (*ref);
        parent.removeChild (child, undo());
    }

    /** Behind the one that it stood behind, wherever that is now. */
    void add (juce::ValueTree parent, const juce::ValueTree& before, int index)
    {
        const auto wanted = before.getChild (index);
        int place = 0;
        for (int i = index; --i >= 0 && place == 0;) place = parent.indexOf (findIn (parent, identityOf (before.getChild (i)))) + 1;

        auto node = original (wanted);
        if (! node.isValid()) node = wanted.createCopy();
        parent.addChild (node, place, undo());

        // It may have lost something before it was taken out, such as what moved its settings.
        if (! node.isEquivalentTo (wanted)) run (node, wanted, node.createCopy());
        if (const auto ref = refOf (node); ref && transaction != nullptr) transaction->added (*ref);
    }

    /** The project's own node, if it was only taken out. The engine then finds the plugin that belongs to it. */
    juce::ValueTree original (const juce::ValueTree& wanted) const
    {
        if (transaction != nullptr && wanted.hasProperty (te::IDs::id))
            for (auto& part : parts)
                if (part.hasType (wanted.getType()) && part[te::IDs::id] == wanted[te::IDs::id] && ! part.getParent().isValid()) return part;
        return {};
    }

    void putInOrder (juce::ValueTree live, juce::StringArray old, juce::StringArray changed) const
    {
        const auto common = [] (juce::StringArray list, const juce::StringArray& other)
        {
            for (int i = list.size(); --i >= 0;) if (! other.contains (list[i])) list.remove (i);
            return list;
        };
        if (common (old, changed) == common (changed, old)) return;

        for (int i = 1; i < old.size(); ++i)
        {
            const int previous = live.indexOf (findIn (live, old[i - 1])), now = live.indexOf (findIn (live, old[i]));
            if (previous >= 0 && now >= 0 && now < previous) live.moveChild (now, previous, undo());
        }
    }
};
}

TrackMemory::TrackMemory (const Project& project, int track) : number (track)
{
    auto* found = project.track (track);
    if (found == nullptr) return;

    // Plugins write their settings into the state only when asked to.
    for (auto* plugin : te::getAllPlugins (project.edit(), false))
        if (auto* owner = plugin->getOwnerTrack(); owner != nullptr && (owner == found || owner->isAChildOf (*found))) plugin->flushPluginStateToValueTree();

    copy = found->state.createCopy();
    collect (found->state, parts);
}

void TrackMemory::setBack (Transaction& t, const TrackMemory& until) const
{
    if (const auto* track = t.project.track (number)) SettingBack { &t, parts }.run (track->state, copy, until.copy);
}

void TrackMemory::setBack (juce::ValueTree song, const TrackMemory& until) const
{
    if (const auto track = findTrack (song, number); track.isValid()) SettingBack { nullptr, parts }.run (track, copy, until.copy);
}
}
