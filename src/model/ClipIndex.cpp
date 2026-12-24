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
            if (clip != nullptr && (int) clip->state[ids::ref] == number) clips.push_back (clip);
        }

    return clips;
}

void ClipIndex::add (const juce::ValueTree& tree)
{
    if (te::Clip::isClipState (tree))
    {
        if (const int number = tree[ids::ref]; number != 0) byNumber[number].push_back (te::EditItemID::fromID (tree));
        return;
    }

    if (mayHoldClips (tree)) for (const auto& child : tree) add (child);
}

void ClipIndex::remove (const juce::ValueTree& tree)
{
    if (te::Clip::isClipState (tree))
    {
        const auto place = byNumber.find (tree[ids::ref]);
        if (place == byNumber.end()) return;
        std::erase (place->second, te::EditItemID::fromID (tree));
        if (place->second.empty()) byNumber.erase (place);
        return;
    }

    if (mayHoldClips (tree)) for (const auto& child : tree) remove (child);
}

void ClipIndex::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    if (property != ids::ref || ! te::Clip::isClipState (tree)) return;
    remove (tree);              // it may be set to what it was
    add (tree);
}
}
