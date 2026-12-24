#pragma once

#include "model/Project.h"
#include "modulation/Modulator.h"
#include "ui/controls/ValueControl.h"

namespace daw::ui
{
/** True if modulators move the parameter. Null counts as not moved. */
bool isMoved (const te::AutomatableParameter*);

/** Between which values a modulator goes: from -1, or from 0, up to 1. */
juce::Range<float> reachOf (const modulation::Modulator&);

/** Lets a control show what moves its parameter: the ring of its modulators and the mark of automation. */
void showMovement (ValueControl&, te::AutomatableParameter*);
}
