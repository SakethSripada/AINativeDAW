#pragma once

#include "model/Ids.h"
#include <tracktion_engine/tracktion_engine.h>
#include <unordered_map>

namespace daw
{
namespace te = tracktion;

/** Knows which of the engine's clips have a number, so that one is found without looking at all of
    them. It watches the state, which covers undo, redo and whatever else changes it. */
class ClipIndex final : private juce::ValueTree::Listener
{
public:
    explicit ClipIndex (te::Edit&);
    ~ClipIndex() override;

    /** One for each lane of a note clip, in no particular order. */
    std::vector<te::Clip*> find (int number) const;

private:
    te::Edit& edit;
    juce::ValueTree state;
    std::unordered_map<int, std::vector<te::EditItemID>> byNumber;
    std::map<te::EditItemID, int> numbers;

    void add (const juce::ValueTree&);
    void remove (const juce::ValueTree&);
    void put (te::EditItemID, int number);
    void take (te::EditItemID);

    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree& child) override                { add (child); }
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree& child, int) override         { remove (child); }
};
}
