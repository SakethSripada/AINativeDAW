#pragma once

#include <juce_data_structures/juce_data_structures.h>

/** Properties and node types this application adds to Tracktion's edit tree.

    Node types carry a prefix because Tracktion reacts to its own names, such as
    NOTE and PATTERN, wherever they appear in the tree. */
namespace daw::ids
{
inline const juce::Identifier patterns    { "DAW_PATTERNS" };
inline const juce::Identifier pattern     { "DAW_PATTERN" };
inline const juce::Identifier lane        { "DAW_LANE" };
inline const juce::Identifier note        { "DAW_NOTE" };

inline const juce::Identifier id          { "id" };
inline const juce::Identifier name        { "name" };
inline const juce::Identifier channel     { "channel" };
inline const juce::Identifier start       { "start" };
inline const juce::Identifier length      { "length" };
inline const juce::Identifier pitch       { "pitch" };
inline const juce::Identifier velocity    { "velocity" };
inline const juce::Identifier mute        { "mute" };

inline const juce::Identifier patternId   { "dawPattern" };
inline const juce::Identifier placementId { "dawPlacement" };
}
