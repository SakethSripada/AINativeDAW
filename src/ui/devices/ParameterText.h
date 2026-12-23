#pragma once

#include "dsp/Processor.h"
#include "ui/controls/ValueControl.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** A value as controls show it: "3.40 kHz", "+1.5 dB", "250 ms". Choices by their name. */
juce::String parameterText (const dsp::ParameterInfo&, double value);

/** What a knob needs to edit a parameter. The label is what stands under it. */
ValueSpec parameterSpec (const dsp::ParameterInfo&, const juce::String& label);

juce::String frequencyText (double hertz);
juce::String timeText (double milliseconds);
}
