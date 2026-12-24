#pragma once

#include "base/Result.h"
#include "dsp/stretch/Stretch.h"
#include <atomic>
#include <juce_core/juce_core.h>
#include <optional>

namespace daw::audio
{
/** Everything that decides what a stretched file sounds like. */
struct StretchOrder
{
    juce::File source;
    std::optional<dsp::Material> material;              // found out if it isn't given
    double semitones = 0;
    bool isReversed = false;                            // the times below are those of the file turned around

    /** From when to when it plays and at what speed, one line after another. The next may begin somewhere
        else in the file, as in a loop. */
    struct Line { double at = 0, seconds = 0, speed = 1; };     // when, where in the file, and seconds of it for each second
    std::vector<Line> lines;
    double length = 0;                                  // seconds of the result

    /** The same for the same sound, also the next time the program runs. Changes when the file does. */
    juce::String key() const;
};

/** Makes the file, which takes about a fiftieth of the time it plays. Any thread but the audio thread. It
    only exists once it is complete. */
Status writeStretched (const StretchOrder&, const juce::File& destination, const std::atomic<bool>& isCanceled);
}
