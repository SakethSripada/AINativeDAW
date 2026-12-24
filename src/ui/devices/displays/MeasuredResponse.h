#pragma once

#include "dsp/core/Math.h"
#include "dsp/spectral/Fft.h"
#include "ui/devices/FrequencyAxis.h"

namespace daw::ui
{
/** How loud a filter lets each frequency through, found by sending a quiet click into a spare
    copy of it. That way the drawing is what is heard, whatever the kind of filter. A short one is
    coarse at the lowest frequencies, but quick enough for a drawing that moves. */
template <int size>
class MeasuredResponseOf
{
public:
    static constexpr int length = size;

    /** `process` filters `length` samples in both buffers. */
    template <typename Process>
    void measure (double newSampleRate, Process&& process)
    {
        sampleRate = newSampleRate;
        std::fill (left.begin(), left.end(), 0.0f);
        std::fill (right.begin(), right.end(), 0.0f);
        left[0] = right[0] = click;
        process (left.data(), right.data());
        fft.forward (left.data(), spectrum.data());
    }

    float decibelsAt (double hz) const
    {
        const double place = juce::jlimit (1.0, length / 2 - 2.0, hz / sampleRate * length);
        const auto bin = (std::size_t) place;
        const auto level = [&] (std::size_t i) { return std::hypot (spectrum[2 * i], spectrum[2 * i + 1]); };
        const double between = level (bin) + (place - (double) bin) * (level (bin + 1) - level (bin));
        return juce::Decibels::gainToDecibels ((float) between / click, -100.0f);
    }

    /** The line across a drawing, for 0 dB at `zero` and a number of pixels for each decibel. */
    juce::Path pathFor (float width, float zero, float pixelsPerDecibel) const
    {
        juce::Path path;
        const FrequencyAxis axis { width };

        for (float x = 0.0f; x <= width; x += 1.0f)
        {
            const float y = zero - decibelsAt (axis.frequencyAt (x)) * pixelsPerDecibel;
            if (x == 0.0f) path.startNewSubPath (x, y);
            else           path.lineTo (x, y);
        }

        return path;
    }

private:
    static constexpr float click = 1.0e-3f;             // too quiet for any saturation in the filter

    double sampleRate = 48000.0;
    dsp::Fft fft { length };
    // The kernels read and write in groups, so there is room for one more.
    dsp::AlignedVector left = dsp::AlignedVector (length + 16), right = left, spectrum = left;
};

using MeasuredResponse = MeasuredResponseOf<8192>;
}
