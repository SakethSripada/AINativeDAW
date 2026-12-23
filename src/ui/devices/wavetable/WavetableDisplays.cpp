#include "WavetableDisplays.h"
#include "dsp/devices/wavetable/LaneFilter.h"
#include "dsp/synth/FactoryTables.h"

namespace daw::ui
{
namespace
{
/** A bright level is still smooth when drawn this small. */
constexpr int drawnLevel = 5;
}

void TableDisplay::valuesChanged()
{
    const auto& table = dsp::FactoryTables::shared().table (device.choice (prefix + "table"));
    const float position = value (prefix + "position") * 0.01f * (float) (table.numFrames() - 1);

    // The synth's own oscillator plays one cycle, so every warp looks as it sounds.
    alignas (64) std::array<float, points> left {}, right {};
    dsp::OscillatorPass pass;
    pass.increment = (std::uint32_t) ((std::uint64_t { 1 } << 32) / points);
    pass.gainLeft = 1.0f;
    pass.position = position;
    const auto warp = (dsp::Warp) device.choice (prefix + "warpMode");
    pass.shape = dsp::warpShape (warp, value (prefix + "warp") * 0.01f);
    dsp::baselineOscillatorKernel() (table.level (drawnLevel), warp, pass, { left.data(), right.data(), points, nullptr });
    wave = left;
}

std::vector<DeviceDisplay::Handle> TableDisplay::handles() const
{
    const float height = (float) getHeight() - 20.0f;
    return { { "Position", { (float) getWidth() - 9.0f, 10.0f + height * (1.0f - value (prefix + "position") * 0.01f) }, {},
               { prefix + "position", [height] (float y) { return 100.0 * (1.0 - (y - 10.0f) / height); } } } };
}

void TableDisplay::draw (juce::Graphics& g)
{
    const auto& table = dsp::FactoryTables::shared().table (device.choice (prefix + "table"));
    const float width = (float) getWidth() - 44.0f, height = (float) getHeight(), amplitude = height * 0.17f;
    const float position = value (prefix + "position") * 0.01f;

    // From the back to the front: higher positions sit higher and further right.
    const auto lineAt = [&] (float place, auto&& sampleAt)
    {
        const float x = 6.0f + place * 20.0f, y = height * (0.76f - 0.5f * place);
        juce::Path path;
        for (int i = 0; i <= points; i += 2)
        {
            const juce::Point<float> p { x + width * (float) i / points, y - juce::jlimit (-1.2f, 1.2f, sampleAt (i % points)) * amplitude };
            if (i == 0) path.startNewSubPath (p);
            else        path.lineTo (p);
        }
        return path;
    };

    const int count = juce::jmin (stacked, table.numFrames());
    for (int i = count; --i >= 0;)
    {
        const float place = count > 1 ? (float) i / (float) (count - 1) : 0.0f;
        const int frame = juce::roundToInt (place * (float) (table.numFrames() - 1));
        g.setColour (colour::outlineHover.withAlpha (0.55f));
        g.strokePath (lineAt (place, [&] (int p) { return table.read (drawnLevel, frame, (double) p / points); }), juce::PathStrokeType (1.0f));
    }

    g.setColour (device.isOn (prefix + "on") ? device.colour() : colour::text2);
    g.strokePath (lineAt (position, [&] (int p) { return wave[(std::size_t) p]; }), juce::PathStrokeType (2.0f));
}

//==============================================================================
void SynthFilterCurve::valuesChanged()
{
    using namespace dsp::wavetable;
    const auto type = (FilterType) device.choice (prefix + "type");
    const FilterSettings settings { value (prefix + "cutoff"), value (prefix + "drive"), value (prefix + "resonance") * 0.01f, value (prefix + "morph") * 0.01f, value (prefix + "mix") * 0.01f };
    const double rate = device.sampleRate();

    response.measure (rate, [&] (float* left, float* right)
    {
        LaneFilter filter;
        std::vector<float> leftMemory (1 << 14), rightMemory (1 << 14);
        filter.start (type, leftMemory, rightMemory);
        filter.setTarget (settings, rate, 1, true);

        if (filter.family() == FilterFamily::comb) return filter.processComb (left, right, MeasuredResponse::length);

        std::array<FilterLane, FilterBatch::size> spare {};
        dsp::AlignedVector silence (MeasuredResponse::length + 16);
        FilterBatch batch;
        for (int i = 0; i < FilterBatch::size; ++i)
        {
            batch.lanes[i] = i == 0 ? &filter.lane() : &spare[(std::size_t) i];
            batch.left[i] = i == 0 ? left : silence.data();
            batch.right[i] = i == 0 ? right : silence.data();
        }
        baselineFilterKernel() (filter.family(), batch, MeasuredResponse::length);
    });

    line = response.pathFor ((float) getWidth(), (float) getHeight() * 0.4f, (float) getHeight() / 60.0f);
}

std::vector<DeviceDisplay::Handle> SynthFilterCurve::handles() const
{
    const FrequencyAxis axis { (float) getWidth() };
    const float height = (float) getHeight() - 20.0f;
    return { { "Cutoff and resonance", { axis.xOf (juce::jlimit (20.0f, 20000.0f, value (prefix + "cutoff"))), 10.0f + height * (1.0f - value (prefix + "resonance") * 0.01f) },
               { prefix + "cutoff", [axis] (float x) { return axis.frequencyAt (x); } },
               { prefix + "resonance", [height] (float y) { return 100.0 * (1.0 - (y - 10.0f) / height); } } } };
}

void SynthFilterCurve::draw (juce::Graphics& g)
{
    FrequencyAxis::drawGrid (g, getLocalBounds());
    const bool isOn = device.isOn (prefix + "on");

    auto filled = line;
    filled.lineTo ((float) getWidth(), (float) getHeight() + 4.0f);
    filled.lineTo (0.0f, (float) getHeight() + 4.0f);
    filled.closeSubPath();
    g.setColour ((isOn ? device.colour() : colour::thumb).withAlpha (0.22f));
    g.fillPath (filled);
    g.setColour (isOn ? colour::on : colour::textOff);
    g.strokePath (line, juce::PathStrokeType (2.0f));
}

//==============================================================================
dsp::LfoSettings LfoDisplay::settings() const
{
    dsp::LfoSettings s;
    s.shape = (dsp::LfoShape) device.choice (prefix + "shape");
    s.numSteps = device.choice (prefix + "steps");
    for (int i = 0; i < dsp::LfoSettings::maxSteps; ++i) s.steps[(std::size_t) i] = value (prefix + "step" + std::to_string (i + 1)) * 0.01f;
    return s;
}

bool LfoDisplay::hasSteps() const
{
    const auto shape = (dsp::LfoShape) device.choice (prefix + "shape");
    return shape == dsp::LfoShape::steps || shape == dsp::LfoShape::points;
}

void LfoDisplay::draw (juce::Graphics& g)
{
    const auto s = settings();
    const float width = (float) getWidth(), middle = (float) getHeight() * 0.5f, reach = middle - 8.0f;
    const int divisions = hasSteps() ? s.numSteps : 4;

    for (int i = 1; i < divisions; ++i)
    {
        g.setColour (colour::line);
        g.fillRect (std::floor (width * (float) i / (float) divisions), 0.0f, 1.0f, (float) getHeight());
    }

    g.setColour (colour::outline);
    g.fillRect (0.0f, std::floor (middle), width, 1.0f);

    // Random shapes hold one value for each cycle, so they need several to be recognised.
    const bool isRandom = s.shape == dsp::LfoShape::sampleAndHold || s.shape == dsp::LfoShape::smoothRandom;
    const double cycles = isRandom ? 8.0 : 1.0, phase = value (prefix + "phase") / 360.0;

    juce::Path path;
    for (float x = 0.0f; x <= width; x += 1.0f)
    {
        const float y = middle - reach * dsp::Lfo::shapeAt (s, phase + juce::jmin (0.9999, (double) x / width) * cycles, 1);
        if (x == 0.0f) path.startNewSubPath (x, y);
        else           path.lineTo (x, y);
    }

    auto filled = path;
    filled.lineTo (width, middle);
    filled.lineTo (0.0f, middle);
    filled.closeSubPath();
    g.setColour (device.colour().withAlpha (0.22f));
    g.fillPath (filled);
    g.setColour (colour::on);
    g.strokePath (path, juce::PathStrokeType (1.5f));
}

void LfoDisplay::press (const juce::MouseEvent& e)
{
    if (! hasSteps() || e.mods.isPopupMenu()) return;
    drawn.clear();
    device.begin ("Draw LFO");
    drawStep (e.position);
}

void LfoDisplay::drawStep (juce::Point<float> p)
{
    const int count = device.choice (prefix + "steps");
    const double phase = std::fmod (juce::jlimit (0.0, 0.9999, (double) p.x / getWidth()) + value (prefix + "phase") / 360.0, 1.0);
    const float middle = (float) getHeight() * 0.5f;
    drawn[1 + juce::jlimit (0, count - 1, (int) (phase * count))] = juce::jlimit (-100.0, 100.0, 100.0 * (middle - p.y) / (middle - 8.0f));

    std::vector<ShownDevice::Value> changes;
    for (auto& [step, height] : drawn) changes.push_back ({ prefix + "step" + std::to_string (step), height });
    device.change (changes);
}

void LfoDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (! drawn.empty() && device.isChanging()) drawStep (e.position);
}

void LfoDisplay::mouseUp (const juce::MouseEvent&)
{
    if (! drawn.empty() && device.isChanging()) device.end (true);
    drawn.clear();
}

Hint LfoDisplay::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    return hasSteps() ? Hint { "LFO", { { "Drag", "Draw the steps" } } } : Hint { "LFO", { { "Shape: Steps or Points", "Draw your own" } } };
}
}
