#include "VocoderView.h"
#include "ui/devices/FrequencyAxis.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
using namespace dsp::vocoder;

void VocoderBands::refresh()
{
    DeviceDisplay::refresh();
    auto* vocoder = device.processor<dsp::VocoderDevice>();
    if (vocoder == nullptr || ! usesBands()) return;
    bool hasMoved = false;

    for (int b = 0; b < mostBands; ++b)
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

void VocoderBands::draw (juce::Graphics& g)
{
    FrequencyAxis::drawGrid (g, getLocalBounds());

    if (! usesBands())
    {
        g.setColour (colour::text3);
        drawText (g, "The mouth follows the whole voice, without bands", TextStyle::body, getLocalBounds(), juce::Justification::centred);
        return;
    }

    const FrequencyAxis axis { (float) getWidth() };
    const int count = juce::roundToInt (value ("bands"));
    const float low = axis.xOf (value ("low")), high = axis.xOf (value ("high")), step = (high - low) / (float) (count - 1);
    const float width = juce::jmax (2.0f, step - 2.0f), bottom = (float) getHeight() - 18.0f, tallest = bottom - 8.0f;

    for (int b = 0; b < count; ++b)
    {
        const float x = low + (float) b * step - 0.5f * width, height = tallest * levels[(std::size_t) b];
        fillRounded (g, { x, bottom - tallest, width, tallest }, colour::lineSection, size::radiusNote);
        if (height > 1.0f) fillRounded (g, { x, bottom - height, width, height }, device.colour(), size::radiusNote);
    }
}

//==============================================================================
VocoderView::VocoderView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (bands);
    addAndMakeVisible (sidechain);
    for (auto* id : { "engine", "source", "wave" }) addChoice (id);
    addChoice ("idle", "Without notes");
    dynamic_cast<ParameterChoice&> (control ("idle")).setLabelWidth (84);
    addSwitch ("freeze", "Freeze");
    addKnobs ({ { "bands", "Bands" }, { "low", "Low" }, { "high", "High" }, { "attack", "Attack" }, { "release", "Release" }, { "shift", "Shift" },
                { "octave", "Octave" }, { "detune", "Detune" }, { "noise", "Noise" }, { "glide", "Glide" },
                { "whiten", "Even out" }, { "consonants", "Consonants" }, { "mix", "Mix" }, { "output", "Output" } });
    refresh();
}

void VocoderView::refresh()
{
    DeviceView::refresh();
    bands.refresh();
    sidechain.refresh();

    const bool usesBands = device.choice ("engine") == bandEngine;
    for (auto* id : { "bands", "low", "high", "whiten" }) setUsed (id, usesBands);

    // The synth also stands in for a track that isn't routed.
    const bool hearsSynth = device.choice ("source") == builtIn || ! sidechain.isUsed();
    for (auto* id : { "wave", "idle", "octave", "detune", "noise", "glide" }) setUsed (id, hearsSynth);
}

void VocoderView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (264).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    auto row = area.removeFromTop (size::controlHeight);
    place ("engine", row.removeFromLeft (80));
    row.removeFromLeft (size::gap);
    place ("freeze", row.removeFromLeft (58));
    sidechain.setBounds (row.removeFromRight (190));
    area.removeFromTop (6);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "bands", "low", "high", "attack", "release", "shift" });
    area.removeFromBottom (8);
    bands.setBounds (area);

    addHeading ("What speaks", right.removeFromTop (headingHeight));
    row = right.removeFromTop (size::controlHeight);
    shareRow (row, { "source", "wave" });
    right.removeFromTop (6);
    place ("idle", right.removeFromTop (size::controlHeight));
    right.removeFromTop (8);
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "octave", "detune", "noise", "glide" });
    right.removeFromTop (8);
    addHeading ("Words and level", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "whiten", "consonants", "mix", "output" });
}
}
