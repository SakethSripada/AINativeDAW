#include "ProjectWatcher.h"
#include "modulation/Modulator.h"
#include "model/Ids.h"

namespace daw::modulation
{
std::shared_ptr<ProjectWatcher> ProjectWatcher::of (te::Edit& edit)
{
    static std::map<te::Edit*, std::weak_ptr<ProjectWatcher>> watchers;
    std::erase_if (watchers, [] (auto& entry) { return entry.second.expired(); });

    auto& existing = watchers[&edit];
    if (auto watcher = existing.lock(); watcher != nullptr && watcher->state == edit.state) return watcher;
    const std::shared_ptr<ProjectWatcher> watcher (new ProjectWatcher (edit));
    existing = watcher;
    return watcher;
}

ProjectWatcher::ProjectWatcher (te::Edit& edit) : state (edit.state)    { state.addListener (this); }
ProjectWatcher::~ProjectWatcher()                                       { cancelPendingUpdate(); state.removeListener (this); }

void ProjectWatcher::changed (const juce::ValueTree& parent, const juce::ValueTree& child)
{
    const auto isTempo = [] (const juce::ValueTree& t) { return t.hasType (te::IDs::TEMPO) || t.hasType (te::IDs::TIMESIG); };
    const auto hasNotes = [] (const juce::ValueTree& t)
    {
        return t.hasType (ids::note) || t.hasType (ids::lane) || t.hasType (ids::pattern) || t.hasType (ids::project) || te::Clip::isClipState (t) || te::TrackList::isTrack (t);
    };

    Modulator::Change change;
    change.isTempo = isTempo (parent) || isTempo (child);
    change.hasNotes = hasNotes (parent) || hasNotes (child);

    for (auto tree = child.hasType (te::IDs::DAW_MODULATOR) ? child : parent; tree.isValid() && ! change.modulator.isValid(); tree = tree.getParent())
        if (tree.hasType (te::IDs::DAW_MODULATOR))
            change.modulator = te::EditItemID::fromID (tree);

    if (! change.isTempo && ! change.hasNotes && ! change.modulator.isValid()) return;

    for (auto* m : modulators)
        if (m->noteChange (change))
            triggerAsyncUpdate();
}

void ProjectWatcher::handleAsyncUpdate()
{
    for (auto* m : modulators) m->update();
}
}
