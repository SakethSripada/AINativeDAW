#include "DrumHit.h"
#include "ui/theme/Surface.h"
#include <cmath>

namespace daw::ui
{
namespace
{
constexpr double rate = 48000.0;
constexpr std::array ids { dsp::drum::noise, dsp::drum::body, dsp::drum::snap };
}

DrumHit::DrumHit (ShownDevice& d, std::string p) : DeviceDisplay (d), prefix (std::move (p))      { keepLayers (0.14f); }

const char* DrumHit::nameOf (Layer layer)       { return layer == snap ? "Snap" : layer == body ? "Body" : "Noise"; }

juce::Colour DrumHit::colorOf (Layer layer) const
{
    return layer == snap ? juce::Colour (0xffffd9bd) : layer == body ? device.color() : juce::Colour (0xffb4bac1);
}

float DrumHit::peakOf (Layer layer) const
{
    const auto& all = levels[(std::size_t) layer];
    return all.empty() ? 0.0f : *std::ranges::max_element (all);
}

void DrumHit::copySettings (dsp::DrumDevice& copy) const
{
    for (int i = 0; i < device.numParameters(); ++i) copy.setParameter ((std::size_t) i, device.value (i));
}

/** The hit until it has died away, with some of its layers silent. */
std::vector<float> DrumHit::play (std::initializer_list<Layer> silent, int longest)
{
    constexpr int blockSize = 512;
    constexpr float silence = 0.004f;                   // of the loudest moment, about -48 dB

    // At its set level and in the middle, without the differences between hits.
    copySettings (spare);
    spare.setParameter (dsp::drum::pan, 0.0f);
    spare.setParameter (dsp::drum::variation, 0.0f);
    for (auto layer : silent) spare.setParameter (ids[(std::size_t) layer], 0.0f);
    spare.prepare ({ rate, blockSize });

    longest = (longest + blockSize - 1) / blockSize * blockSize;
    std::vector<float> left ((std::size_t) longest), right (left);
    const dsp::NoteEvent on { .velocity = 1.0f };
    float loudest = 0.0f;
    int lastHeard = 0;
    for (int start = 0; start < longest; start += blockSize)
    {
        dsp::Block block { .left = left.data() + start, .right = right.data() + start, .numSamples = blockSize };
        if (start == 0) block.events = { &on, 1 };
        spare.process (block);

        const auto range = juce::FloatVectorOperations::findMinAndMax (block.left, block.numSamples);
        const float peak = juce::jmax (-range.getStart(), range.getEnd());
        loudest = juce::jmax (loudest, peak);
        if (peak > loudest * silence) lastHeard = start + block.numSamples;
        else if (start - lastHeard > (int) rate / 4) break;
    }
    left.resize ((std::size_t) lastHeard);
    return left;
}

void DrumHit::valuesChanged()
{
    const auto whole = play ({}, 4 * (int) rate);
    end = (double) whole.size() / rate;
    span = 0.25;
    while (span < end * 1.05 && span < 4.0) span *= 2.0;
    const auto range = juce::FloatVectorOperations::findMinAndMax (whole.data(), (int) whole.size());
    const float loudest = juce::jmax (1.0e-4f, -range.getStart(), range.getEnd());

    std::optional<Layer> now;
    for (int i = 0; i < numLayers; ++i)
    {
        const auto layer = (Layer) i;
        auto audio = layer == noise ? play ({ body, snap }, (int) whole.size()) : layer == body ? play ({ noise, snap }, (int) whole.size()) : play ({ snap }, (int) whole.size());
        if (layer == snap)
        {
            // It has no sound of its own, but makes the others start harder. That is over soon, although it can leave
            // the rest a little earlier or later.
            audio.resize (whole.size(), 0.0f);
            for (std::size_t n = 0; n < audio.size(); ++n) audio[n] = (whole[n] - audio[n]) * (float) std::exp (-(double) n / (0.012 * rate));
        }
        auto& level = levels[(std::size_t) i];
        level.assign ((std::size_t) juce::jmax (1, getWidth()), 0.0f);
        for (std::size_t n = 0; n < audio.size(); ++n)
        {
            auto& at = level[juce::jmin (level.size() - 1, (std::size_t) ((double) n / rate / span * (double) level.size()))];
            at = juce::jmax (at, juce::jmin (1.0f, std::abs (audio[n]) / loudest));
        }

        const float setting = value (prefix + std::string (dsp::drum::parameterTable[ids[(std::size_t) i]].id));
        if (std::exchange (settings[(std::size_t) i], setting) != setting && device.isChanging()) now = layer;
    }
    if (now) turned = now;
}

void DrumHit::refresh()
{
    DeviceDisplay::refresh();
    if (turned && ! device.isChanging())
    {
        turned.reset();
        renewShape();
    }
}

std::vector<DeviceDisplay::Handle> DrumHit::handles() const
{
    if (end <= 0.0) return {};
    const float at = (float) (end / span * getWidth());
    return { { "Length", { at, 0.0f }, { prefix + "length", [at, length = value (prefix + "length")] (float x) { return (double) (length * x / at); } }, {}, true } };
}

void DrumHit::drawLayer (juce::Graphics& g, Layer layer, juce::Rectangle<float> area) const
{
    const auto& level = levels[(std::size_t) layer];
    if (level.empty() || peakOf (layer) < 0.002f) return;
    const auto tint = colorOf (layer).withMultipliedAlpha (! turned || *turned == layer ? 1.0f : 0.4f);
    const float bottom = area.getBottom();

    if (layer == noise)
    {
        // Bars, because hiss has no line of its own.
        juce::RectangleList<float> bars;
        for (std::size_t i = 0; i < level.size(); i += 4)
        {
            float highest = 0.0f;
            for (std::size_t k = i; k < juce::jmin (level.size(), i + 4); ++k) highest = juce::jmax (highest, level[k]);
            if (highest > 0.004f) bars.addWithoutMerging ({ (float) i, bottom - highest * area.getHeight(), 2.5f, highest * area.getHeight() });
        }
        g.setGradientFill (juce::ColourGradient::vertical (tint, area.getY(), tint.darker (0.8f), bottom));
        g.fillRectList (bars);
        return;
    }

    juce::Path shape;
    shape.startNewSubPath (0.0f, bottom);
    for (std::size_t i = 0; i < level.size(); ++i) shape.lineTo ((float) i, bottom - level[i] * area.getHeight());
    shape.lineTo ((float) level.size(), bottom);
    shape.closeSubPath();
    g.setGradientFill (layer == snap ? juce::ColourGradient::vertical (tint, area.getY(), juce::Colour (0xffff9650).withAlpha (0.55f * tint.getFloatAlpha()), bottom)
                                     : juce::ColourGradient::vertical (tint.withMultipliedAlpha (0.92f), area.getY(), tint.darker (0.5f).withMultipliedAlpha (0.45f), bottom));
    g.fillPath (shape);
}

void DrumHit::drawShape (juce::Graphics& g)
{
    const bool isTall = getHeight() > 100;
    const auto area = getLocalBounds().toFloat().withTrimmedTop (isTall ? 26.0f : 8.0f).withTrimmedBottom (16.0f);
    const PixelGrid grid (g);
    for (int i = 1; i < 5; ++i)
    {
        const double seconds = span * i / 5.0;
        const float x = grid.x ((float) (seconds / span * getWidth()));
        g.setColour (color::lineBar);
        g.fillRect (grid.down (x, area.getY(), area.getHeight()));
        if (std::abs (x - (float) (end / span * getWidth())) < 30.0f) continue;     // where the marker for the length would cross it
        g.setColour (color::text3);
        drawText (g, juce::String (juce::roundToInt (seconds * 1000.0)) + " ms", TextStyle::small, { (int) x - 30, getHeight() - 15, 60, 14 }, juce::Justification::centred);
    }

    for (auto layer : { noise, body, snap }) drawLayer (g, layer, area);
    g.setColour (juce::Colours::white.withAlpha (0.16f));
    g.fillRect (grid.across (0.0f, area.getBottom(), (float) getWidth()));

    if (! isTall) return;
    int x = 12;
    for (auto layer : { snap, body, noise })
    {
        const bool isHeard = peakOf (layer) >= 0.002f;
        fillRounded (g, juce::Rectangle<float> (7.0f, 7.0f).withPosition ((float) x, 9.0f), isHeard ? colorOf (layer) : color::thumb, 2.0f);
        g.setColour (isHeard ? color::text2 : color::textOff);
        const int width = juce::roundToInt (textWidth (nameOf (layer), TextStyle::small)) + 4;
        drawText (g, nameOf (layer), TextStyle::small, { x + 12, 5, width, 15 });
        x += width + 24;
    }
}
}
