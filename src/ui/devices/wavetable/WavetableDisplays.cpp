#include "WavetableDisplays.h"
#include "dsp/synth/LaneFilter.h"
#include "ui/theme/Surface.h"
#include <utility>

namespace daw::ui
{
void SynthFilterCurve::refresh()
{
    DeviceDisplay::refresh();
    if (motion == nullptr) return;

    notes.update (device, secondsNow());
    const auto* note = motion->isMoving (prefix + "cutoff") && device.isOn (prefix + "on") ? notes.latest() : nullptr;
    const float now = note != nullptr ? motion->at (prefix + "cutoff", note) : 0.0f;
    if (std::abs (movedCutoff - now) <= 0.004f * now) return;            // less than can be seen
    movedCutoff = now;
    const auto before = std::exchange (moved, note != nullptr ? lineFor (movedResponse, now) : juce::Path());
    for (auto* line : { &before, &std::as_const (moved) }) if (! line->isEmpty()) repaint (line->getBounds().expanded (3.0f).getSmallestIntegerContainer());
}

void SynthFilterCurve::valuesChanged()        { line = lineFor (response, value (prefix + "cutoff")); }

template <class Response>
juce::Path SynthFilterCurve::lineFor (Response& measured, float cutoff) const
{
    using namespace dsp::polysynth;
    const auto type = (FilterType) device.choice (prefix + "type");
    const FilterSettings settings { cutoff, value (prefix + "drive"), value (prefix + "resonance") * 0.01f, value (prefix + "morph") * 0.01f, value (prefix + "mix") * 0.01f };
    const double rate = device.sampleRate();

    measured.measure (rate, [&] (float* left, float* right)
    {
        LaneFilter filter;
        std::vector<float> leftMemory (1 << 14), rightMemory (1 << 14);
        filter.start (type, leftMemory, rightMemory);
        filter.setTarget (settings, rate, 1, true);

        if (filter.family() == FilterFamily::comb) return filter.processComb (left, right, Response::length);

        std::array<FilterLane, FilterBatch::size> spare {};
        dsp::AlignedVector silence (Response::length + 16);
        FilterBatch batch;
        for (int i = 0; i < FilterBatch::size; ++i)
        {
            batch.lanes[i] = i == 0 ? &filter.lane() : &spare[(std::size_t) i];
            batch.left[i] = i == 0 ? left : silence.data();
            batch.right[i] = i == 0 ? right : silence.data();
        }
        baselineFilterKernel() (filter.family(), batch, Response::length);
    });

    const float height = (float) getHeight() - top();
    return measured.pathFor ((float) getWidth(), top() + height * 0.4f, height / 60.0f);
}

std::vector<DeviceDisplay::Handle> SynthFilterCurve::handles() const
{
    const FrequencyAxis axis { (float) getWidth() };
    const float height = (float) getHeight() - 20.0f - top();
    return { { "Cutoff and resonance", { axis.xOf (juce::jlimit (20.0f, 20000.0f, value (prefix + "cutoff"))), top() + 10.0f + height * (1.0f - value (prefix + "resonance") * 0.01f) },
               { prefix + "cutoff", [axis] (float x) { return axis.frequencyAt (x); } },
               { prefix + "resonance", [height, from = top() + 10.0f] (float y) { return 100.0 * (1.0 - (y - from) / height); } } } };
}

void SynthFilterCurve::drawGround (juce::Graphics& g)   { FrequencyAxis::drawGrid (g, getLocalBounds().withTrimmedTop (juce::roundToInt (top()))); }

void SynthFilterCurve::drawShape (juce::Graphics& g)
{
    drawLitCurve (g, line, device.isOn (prefix + "on") ? device.color() : color::thumb, top(), (float) getHeight());
}

void SynthFilterCurve::draw (juce::Graphics& g)
{
    g.setColour (color::modulation.withAlpha (0.75f));
    g.strokePath (moved, juce::PathStrokeType (1.3f));
}

//==============================================================================
void LfoDisplay::draw (juce::Graphics& g)
{
    dsp::LfoSettings s;
    s.shape = (dsp::LfoShape) device.choice (prefix + "shape");
    const float width = (float) getWidth(), middle = (float) getHeight() * 0.5f, reach = middle - 8.0f;

    const PixelGrid grid (g);
    g.setColour (color::lineBar);
    for (int i = 1; i < 4; ++i) g.fillRect (grid.down (width * (float) i / 4.0f, 0.0f, (float) getHeight()));
    g.setColour (color::line);
    g.fillRect (grid.across (0.0f, middle, width));

    // Random shapes hold one value for each cycle, so they need several to be recognized.
    const bool isRandom = s.shape == dsp::LfoShape::sampleAndHold || s.shape == dsp::LfoShape::smoothRandom;
    const double cycles = isRandom ? 8.0 : 1.0, phase = value (prefix + "phase") / 360.0;

    juce::Path path;
    for (float x = 0.0f; x <= width; x += 1.0f)
    {
        const float y = middle - reach * dsp::Lfo::shapeAt (s, phase + juce::jmin (0.9999, (double) x / width) * cycles, 1);
        if (x == 0.0f) path.startNewSubPath (x, y);
        else           path.lineTo (x, y);
    }

    drawLitCurve (g, path, device.color(), middle - reach, (float) getHeight());
}
}
