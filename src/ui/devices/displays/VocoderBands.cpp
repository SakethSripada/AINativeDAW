#include "VocoderBands.h"
#include "ui/devices/FrequencyAxis.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
using namespace dsp::vocoder;

void VocoderBands::refresh()
{
    DeviceDisplay::refresh();
    auto* vocoder = device.processor<dsp::VocoderDevice>();
    if (vocoder == nullptr) return;
    bool hasMoved = false;

    const bool isPlaying = device.workspace.transport.isPlaying();
    const float loud = isPlaying ? juce::jlimit (0.0f, 1.0f, 1.0f + (device.meter (0) + 6.0f) / 36.0f) : 0.0f, eased = loudness + (loud - loudness) * 0.4f;
    const float before = loudness;
    loudness = std::abs (eased - loud) < 0.004f ? loud : eased;
    if (loudness != before) hasMoved = ! usesBands();

    for (int b = 0; b < mostBands && usesBands(); ++b)
    {
        auto& shown = levels[(std::size_t) b];
        const float now = juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (vocoder->bandLevel (b), -100.0f) / 60.0f);
        const float next = juce::jmax (now, shown - 0.04f);
        hasMoved = hasMoved || std::abs (next - shown) > 0.003f;
        shown = next;
    }

    if (hasMoved) repaint();
}

std::vector<DeviceDisplay::Handle> VocoderBands::handles() const
{
    if (! usesBands()) return {};
    const FrequencyAxis axis { (float) getWidth() };
    const auto line = [&] (const char* name, const char* id) -> Handle
    {
        return { name, { axis.xOf (value (id)), (float) getHeight() * 0.5f }, { id, [axis] (float x) { return axis.frequencyAt (x); } }, {}, true };
    };
    return { line ("Low", "low"), line ("High", "high") };
}

juce::Rectangle<float> VocoderBands::bandArea (int band) const
{
    const FrequencyAxis axis { (float) getWidth() };
    const float low = axis.xOf (value ("low")), high = axis.xOf (value ("high")), step = (high - low) / juce::jmax (1.0f, std::round (value ("bands")) - 1.0f);
    const float width = juce::jmax (2.0f, step - 2.0f), bottom = (float) getHeight() - 18.0f;
    return { low + (float) band * step - 0.5f * width, 10.0f, width, bottom - 10.0f };
}

void VocoderBands::drawGround (juce::Graphics& g)
{
    if (usesBands()) FrequencyAxis::drawGrid (g, getLocalBounds());
}

void VocoderBands::drawShape (juce::Graphics& g)
{
    if (! usesBands()) return;
    for (int b = 0; b < juce::roundToInt (value ("bands")); ++b) fillRounded (g, bandArea (b), juce::Colours::white.withAlpha (0.055f), size::radiusNote);
}

void VocoderBands::draw (juce::Graphics& g)
{
    if (! usesBands()) return drawMouth (g);

    const auto accent = device.color();
    juce::RectangleList<float> bars, tips;
    for (int b = 0; b < juce::roundToInt (value ("bands")); ++b)
    {
        const auto area = bandArea (b);
        const float height = area.getHeight() * levels[(std::size_t) b];
        if (height < 1.5f) continue;
        bars.addWithoutMerging (area.withTop (area.getBottom() - height));
        tips.addWithoutMerging (area.withTop (area.getBottom() - height).withHeight (2.0f));
    }
    g.setGradientFill (juce::ColourGradient::vertical (accent, 10.0f, accent.interpolatedWith (juce::Colours::black, 0.65f), (float) getHeight() - 18.0f));
    g.fillRectList (bars);
    g.setColour (accent.interpolatedWith (juce::Colours::white, 0.55f));
    g.fillRectList (tips);

    if (! device.isOn ("freeze")) return;
    g.setColour (juce::Colour (0xffbfe4ff));
    drawText (g, "Vowel held", TextStyle::smallStrong, getLocalBounds().reduced (10, 6).removeFromTop (14), juce::Justification::centredRight);
}

void VocoderBands::drawMouth (juce::Graphics& g) const
{
    const auto center = getLocalBounds().toFloat().getCentre();
    const float w = juce::jmin ((float) getWidth() * 0.22f, (float) getHeight() * 0.62f), open = (float) getHeight() * (0.02f + 0.24f * loudness), lip = (float) getHeight() * 0.075f;

    const auto lips = [&] (float grow, float gap)
    {
        juce::Path p;
        p.startNewSubPath (center.x - w - grow, center.y);
        p.cubicTo (center.x - w * 0.5f, center.y - gap * 1.5f - grow, center.x - w * 0.18f, center.y - gap * 1.6f - grow, center.x, center.y - gap * 1.25f - grow);
        p.cubicTo (center.x + w * 0.18f, center.y - gap * 1.6f - grow, center.x + w * 0.5f, center.y - gap * 1.5f - grow, center.x + w + grow, center.y);
        p.cubicTo (center.x + w * 0.5f, center.y + gap * 1.8f + grow * 1.2f, center.x - w * 0.5f, center.y + gap * 1.8f + grow * 1.2f, center.x - w - grow, center.y);
        p.closeSubPath();
        return p;
    };
    const auto accent = device.color();
    g.setGradientFill (juce::ColourGradient::vertical (accent, center.y - open - lip, accent.interpolatedWith (juce::Colours::black, 0.45f), center.y + open + lip));
    g.fillPath (lips (lip, open));
    g.setColour (juce::Colour (0xff170c0b));
    g.fillPath (lips (0.0f, open));
    g.setColour (color::text2);
    drawText (g, device.isOn ("freeze") ? "Vowel held" : "The mouth follows the whole voice, without bands", TextStyle::small, getLocalBounds().removeFromBottom (24), juce::Justification::centred);
}
}
