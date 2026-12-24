#pragma once

#include "ui/support/Scene.h"

namespace daw::ui
{
/** "5" for the start of bar 5, "5.3" for its third beat, "5.3.2" for the second sixteenth of
    that beat. With all three parts it keeps its width, for counters. */
juce::String barText (const notation::BarMap&, Ticks, bool withAllParts = false);
juce::String barText (const Scene&, Ticks, bool withAllParts = false);

/** "2 bars", "3 beats" or "1.5 beats", with bars as they are at the start. */
juce::String lengthText (const notation::BarMap&, Ticks);
juce::String lengthText (const Scene&, Ticks);

/** Minutes, seconds and tenths: "1:04.5". */
juce::String clockText (double seconds);

/** "+2 bars" or a real minus sign, for the distance of a drag. */
juce::String distanceText (const Scene&, Ticks);
}
