#include "Movement.h"
#include "modulation/Curve.h"

namespace daw::ui
{
using modulation::Type;

bool isMoved (const te::AutomatableParameter* p)    { return p != nullptr && p->hasActiveModifierAssignments(); }

juce::Range<float> reachOf (const modulation::Modulator& m)
{
    const auto isOn = [&] (std::size_t setting) { return m.parameters()[setting]->getCurrentExplicitValue() > 0.5f; };

    switch (m.type())
    {
        case Type::lfo:     return { isOn (modulation::LfoParameter::polarity) ? 0.0f : -1.0f, 1.0f };
        case Type::random:  return { isOn (modulation::RandomParameter::polarity) ? 0.0f : -1.0f, 1.0f };
        case Type::steps:
        {
            const auto steps = modulation::parseSteps (m.state[ids::modulatorValues].toString().toStdString());
            if (! steps) return { 0.0f, 0.0f };                 // a new one has none, and moves nothing
            const auto [low, high] = std::ranges::minmax (*steps);

            // Until the first note, one that starts with the notes stands at 0.
            const auto reach = juce::Range<float> (low, high);
            return isOn (modulation::StepsParameter::start) ? reach.getUnionWith (0.0f) : reach;
        }

        case Type::envelope: case Type::follower: case Type::notes: case Type::macro: break;
    }

    return { 0.0f, 1.0f };
}

void showMovement (ValueControl& control, te::AutomatableParameter* p)
{
    control.setAutomated (p != nullptr && p->hasAutomationPoints());
    if (! isMoved (p)) return control.setMovement ({});

    float low = p->valueRange.convertTo0to1 (p->getCurrentBaseValue()), high = low;

    for (auto& a : p->getAssignments())
        for (auto& source : modulation::modulatorsOf (*p))
        {
            if (! a->isForModifierSource (*source)) continue;
            const auto reach = reachOf (*source);
            const auto at = [&] (float input) { return te::AutomatableParameter::mapModifierValue (input, a->offset, a->value, a->curve); };
            const auto ends = juce::Range<float>::between (at (reach.getStart()), at (reach.getEnd()));
            low += ends.getStart();
            high += ends.getEnd();
        }

    const auto& range = control.spec().range;
    const auto shown = [&] (float value) { return range.convertTo0to1 (juce::jlimit (range.start, range.end, (double) value)); };
    const auto position = [&] (float fraction) { return shown (p->valueRange.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, fraction))); };
    control.setMovement (Movement { position (low), position (high), shown (p->getCurrentValue()) });
}
}
