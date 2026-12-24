#include "ClipIndex.h"

namespace daw
{
namespace
{
/** Tracks hold clips, and groups hold tracks. Nothing else that is added has any. */
bool mayHoldClips (const juce::ValueTree& tree)     { return te::TrackList::isTrack (tree); }
}

ClipIndex::ClipIndex (te::Edit& e) : edit (e), state (e.state)
{
    for (const auto& child : state) add (child);
    state.addListener (this);
}

ClipIndex::~ClipIndex()                             { state.removeListener (this); }

std::vector<te::Clip*> ClipIndex::find (int number) const
{
    std::vector<te::Clip*> clips;
    if (const auto found = byNumber.find (number); found != byNumber.end())
        for (auto id : found->second)
        {
            // The engine's cache can still know an object that was deleted, or have lost the one that undo made in its place.
            auto* clip = edit.clipCache.findItem (id);
            if (clip == nullptr || clip->getTrack() == nullptr) clip = te::findClipForID (edit, id);
            if (clip != nullptr) clips.push_back (clip);
        }

    return clips;
}

void ClipIndex::put (te::EditItemID id, int number)
{
    take (id);
    if (number == 0) return;
    numbers[id] = number;
    byNumber[number].push_back (id);
}

void ClipIndex::take (te::EditItemID id)
{
    const auto known = numbers.find (id);
    if (known == numbers.end()) return;
    const auto place = byNumber.find (known->second);
    std::erase (place->second, id);
    if (place->second.empty()) byNumber.erase (place);
    numbers.erase (known);
}

void ClipIndex::add (const juce::ValueTree& tree)
{
    if (te::Clip::isClipState (tree)) return put (te::EditItemID::fromID (tree), tree[ids::ref]);
    if (mayHoldClips (tree)) for (const auto& child : tree) add (child);
}

void ClipIndex::remove (const juce::ValueTree& tree)
{
    if (te::Clip::isClipState (tree)) return take (te::EditItemID::fromID (tree));
    if (mayHoldClips (tree)) for (const auto& child : tree) remove (child);
}

void ClipIndex::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    if (property == ids::ref && te::Clip::isClipState (tree)) put (te::EditItemID::fromID (tree), tree[ids::ref]);
}
}
