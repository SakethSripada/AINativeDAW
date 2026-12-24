#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include <memory>
#include <vector>

namespace daw::modulation
{
namespace te = tracktion;

class Modulator;

/** Tells the modulators of a project when something changed that they depend on. There is one
    for each project, because hundreds of modulators would otherwise each look at every change.
    Message thread only. */
class ProjectWatcher final : private juce::ValueTree::Listener,
                             private juce::AsyncUpdater
{
public:
    static std::shared_ptr<ProjectWatcher> of (te::Edit&);
    ~ProjectWatcher() override;

    void add (Modulator& m)             { modulators.push_back (&m); triggerAsyncUpdate(); }
    void remove (Modulator& m)          { std::erase (modulators, &m); }

private:
    explicit ProjectWatcher (te::Edit&);

    juce::ValueTree state;
    std::vector<Modulator*> modulators;

    void changed (const juce::ValueTree& parent, const juce::ValueTree& child);
    void valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier&) override   { changed (tree, {}); }
    void valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree& child) override       { changed (parent, child); }
    void valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree& child, int) override { changed (parent, child); }
    void handleAsyncUpdate() override;
};
}
