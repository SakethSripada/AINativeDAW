#pragma once

#include "ui/theme/Theme.h"

namespace daw::ui
{
/** What a knob is made of. It belongs to the device, so that the hand knows where it is. */
enum class Cap { slate, metal, bone, scallop, candy, halo, disc };

/** Everything about a cap that changes its picture. */
struct CapLook
{
    Cap cap = Cap::slate;
    juce::Colour accent;                // of the device; only candy, halo and disc show it
    bool isHovered = false, isEnabled = true;
};

/** The body in its circle, with the light from above. Scallop turns with the value, the others don't: their
    pointer is drawn apart. An angle of 0 points up. */
void drawCapBody (juce::Graphics&, juce::Point<float> center, float radius, float angle, const CapLook&);
void drawCapPointer (juce::Graphics&, juce::Point<float> center, float radius, float angle, const CapLook&);

/** The step of a picture that shows a cap at this angle: always 0 but for scallop, which looks the same after
    each of its nine hollows and so needs only a few pictures for a whole turn. */
int capStep (Cap, float angle);
float angleOfStep (int step);
}
