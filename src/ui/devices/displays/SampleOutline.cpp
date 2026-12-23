#include "SampleOutline.h"

namespace daw::ui
{
bool SampleOutline::update (const std::shared_ptr<const dsp::SampleBuffer>& newSample, int width, double from, double to)
{
    if (newSample == sample && (newSample == nullptr || (int) columns.size() == width) && from == shownFrom && to == shownTo) return false;
    sample = newSample;
    shownFrom = from;
    shownTo = to;
    columns.assign (sample != nullptr ? (std::size_t) juce::jmax (0, width) : 0u, {});
    if (columns.empty()) return true;

    // The lower octaves are the same audio with fewer samples. A few per pixel are enough.
    int octave = 0;
    const double frames = (double) sample->numFrames() * (to - from);
    while (octave + 1 < dsp::SampleBuffer::numOctaves && frames / std::exp2 (octave + 1) > 64.0 * width) ++octave;

    const auto count = sample->numFrames (octave);
    const double first = from * (double) count, perColumn = (to - from) * (double) count / width;

    for (std::size_t i = 0; i < columns.size(); ++i)
    {
        const auto start = juce::jlimit<std::int64_t> (0, count - 1, (std::int64_t) (first + perColumn * (double) i));
        const auto end = juce::jlimit<std::int64_t> (start + 1, count, (std::int64_t) (first + perColumn * (double) (i + 1)) + 1);

        juce::Range<float> range;
        for (int c = 0; c < (sample->isStereo() ? 2 : 1); ++c)
        {
            const auto found = juce::FloatVectorOperations::findMinAndMax (sample->channel (c, octave) + start, (int) (end - start));
            range = c == 0 ? found : range.getUnionWith (found);
        }

        columns[i] = { range.getStart(), range.getEnd() };
    }

    return true;
}

void SampleOutline::draw (juce::Graphics& g, juce::Rectangle<float> area, int first, int last, float gain) const
{
    juce::RectangleList<float> bars;
    first = juce::jmax (0, first);
    last = juce::jmin (last, (int) columns.size());
    bars.ensureStorageAllocated (juce::jmax (0, last - first));

    const float centre = area.getCentreY(), half = area.getHeight() * 0.5f;
    for (int i = first; i < last; ++i)
    {
        const auto& c = columns[(std::size_t) i];
        const float high = juce::jlimit (-1.0f, 1.0f, c.high * gain) * half, low = juce::jlimit (-1.0f, 1.0f, c.low * gain) * half;
        bars.addWithoutMerging ({ area.getX() + (float) i, centre - high, 1.0f, juce::jmax (1.0f, high - low) });
    }

    g.fillRectList (bars);
}
}
