#pragma once

#include "dsp/sample/SampleBuffer.h"
#include "ui/theme/Theme.h"

namespace daw::ui
{
/** The outline of a sample at one width: the lowest and highest value under every pixel. */
class SampleOutline
{
public:
    /** Reads the sample again only if it, the width or the part shown has changed. True if so. */
    bool update (const std::shared_ptr<const dsp::SampleBuffer>&, int width, double from = 0.0, double to = 1.0);

    bool isEmpty() const                    { return columns.empty(); }

    /** Draws columns [first, last) in the current colour. */
    void draw (juce::Graphics&, juce::Rectangle<float> area, int first, int last, float gain = 1.0f) const;

private:
    std::shared_ptr<const dsp::SampleBuffer> sample;
    double shownFrom = 0.0, shownTo = 1.0;
    struct Column { float low = 0.0f, high = 0.0f; };
    std::vector<Column> columns;
};
}
