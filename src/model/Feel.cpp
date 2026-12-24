#include "Feel.h"
#include "model/Ids.h"

namespace daw
{
using notation::Groove;

namespace
{
constexpr notation::Ticks sixteenth = notation::ticksPerBeat / 4;

std::optional<Groove> ownFeel (const te::Edit& edit, const juce::ValueTree& tree)
{
    if (const auto text = tree[ids::groove].toString(); text.isNotEmpty())
        if (auto groove = notation::parseGroove (text.toStdString())) return *groove;

    if (const auto amount = swingOf (tree)) return notation::swing (*amount * 0.01, swingStepOf (edit));
    return {};
}
}

std::optional<double> swingOf (const juce::ValueTree& tree)
{
    if (! tree.hasProperty (ids::swing)) return {};
    return (double) tree[ids::swing];
}

double shareOfSwing (const te::Track& track)            { return track.state.getProperty (ids::swing, 100.0); }

notation::Ticks swingStepOf (const te::Edit& edit)
{
    return (juce::int64) edit.state.getChildWithName (ids::project).getProperty (ids::swingStep, (juce::int64) sixteenth);
}

Groove feelOf (const te::Track& track, const juce::ValueTree& pattern, notation::Ticks bar)
{
    auto feel = ownFeel (track.edit, pattern);
    if (! feel) feel = ownFeel (track.edit, track.edit.state.getChildWithName (ids::project));
    return feel ? feel->inBars (bar).scaled (shareOfSwing (track) * 0.01) : Groove();
}
}
