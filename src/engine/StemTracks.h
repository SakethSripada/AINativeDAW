#pragma once

#include "model/Project.h"

namespace daw
{
/** What has to run so that one track can be rendered alone the way it sounds in the mix: the
    groups it is in, and every track that feeds it through a send or a sidechain. The latter
    aren't heard.

    Tracktion's own search takes whole groups or leaves the group's devices out. */
class StemTracks
{
public:
    /** Changes the edit until this is deleted, so it should be a copy. Message thread. */
    explicit StemTracks (te::Track&);
    ~StemTracks();

    const juce::Array<te::EditItemID>& heard() const        { return heardTracks; }
    const juce::Array<te::EditItemID>& muted() const        { return mutedTracks; }

private:
    juce::Array<te::EditItemID> heardTracks, mutedTracks;
    std::vector<te::Plugin::Ptr> silencers;
    std::vector<juce::ValueTree> sends;                 // of the tracks that aren't heard themselves

    static void addSourcesOf (te::Track&, std::vector<te::Track*>& found);
};
}
