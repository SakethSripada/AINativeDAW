#pragma once

#include "ui/mixer/LoudnessTarget.h"
#include "ui/mixer/StripLayout.h"

namespace daw::ui
{
/** What the user wants to see in the mixer, for every project. */
struct MixerChoices
{
    StripWidth width = StripWidth::normal;
    bool showsInserts = true, showsSends = true, showsRouting = true;
    bool turnsWidth = false;                    // the knobs of the strips set the stereo width, not the pan
    int target = 0;                             // in loudnessTargets()

    /** One word for each that differs from the usual. Words that aren't known are passed over. */
    juce::String toText() const;
    static MixerChoices fromText (const juce::String&);

    bool operator== (const MixerChoices&) const = default;
};
}
