#include "CrushView.h"
#include "dsp/devices/crush/CrushDevice.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
CrushedWave::CrushedWave (ShownDevice& d) : DeviceDisplay (d), spare (dsp::CrushDevice::create())
{
    spare->prepare ({ 48000.0, 512 });
}

void CrushedWave::valuesChanged()
{
    for (int i = 0; i < device.numParameters(); ++i)
    {
        // Steps are drawn as steps, however smooth they sound.
        const auto& id = device.info (i).id;
        const bool isLeftOut = id == "smooth" || id == "bypass" || id == "output" || id == "followNotes";
        spare->setParameter ((std::size_t) i, isLeftOut ? 0.0f : device.value (i));
    }

    spare->reset();
    const int lead = 480, late = spare->latencySamples();       // lets the filters settle
    std::array<float, lead + length + 512> left {};
    const auto wave = [] (int i) { return 0.8f * (float) std::sin (juce::MathConstants<double>::twoPi * (double) i * 1.5 / length); };
    for (std::size_t i = 0; i < left.size(); ++i) left[i] = wave ((int) i - lead);
    auto right = left;

    for (std::size_t at = 0; at + 512 <= left.size(); at += 512)
    {
        dsp::Block block { left.data() + at, right.data() + at, 512 };
        spare->process (block);
    }

    for (int i = 0; i < length; ++i)
    {
        before[(std::size_t) i] = wave (i);
        after[(std::size_t) i] = left[(std::size_t) juce::jmin (lead + i + late, 3 * 512 - 1)];
    }
}

std::vector<DeviceDisplay::Handle> CrushedWave::handles() const
{
    const ParameterAxis rate (device, "rate"), bits (device, "bits");
    const float width = (float) getWidth() - 20.0f, height = (float) getHeight() - 20.0f;
    return { { "Rate and bits", { 10.0f + width * rate.fractionOf (value ("rate")), 10.0f + height * (1.0f - bits.fractionOf (value ("bits"))) },
               { "rate", [rate, width] (float x) { return rate.valueAt ((x - 10.0f) / width); } },
               { "bits", [bits, height] (float y) { return bits.valueAt (1.0f - (y - 10.0f) / height); } } } };
}

void CrushedWave::draw (juce::Graphics& g)
{
    const auto width = (float) getWidth(), half = (float) getHeight() * 0.5f;
    g.setColour (color::line);
    g.fillRect (PixelGrid (g).across (0.0f, half, width));

    const auto pathOf = [&] (const std::array<float, length>& wave)
    {
        juce::Path path;
        for (int i = 0; i < length; ++i)
        {
            const juce::Point<float> p { (float) i * width / (length - 1), half - juce::jlimit (-1.1f, 1.1f, wave[(std::size_t) i]) * (half - 8.0f) / 1.1f };
            if (i == 0) path.startNewSubPath (p);
            else        path.lineTo (p);
        }
        return path;
    };

    g.setColour (color::outlineHover);
    g.strokePath (pathOf (before), juce::PathStrokeType (1.0f));
    drawLitCurve (g, pathOf (after), device.color(), 0.0f, half, false);
}

//==============================================================================
CrushView::CrushView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (wave);
    addKnobs ({ { "drive", "Drive" }, { "bits", "Bits" }, { "dither", "Dither" }, { "rate", "Rate" }, { "jitter", "Jitter" }, { "smooth", "Smooth" },
                { "highCut", "High cut" }, { "mix", "Mix" }, { "output", "Output" } });
    addChoice ("scale", "Steps");
    addSwitch ("cleanInput", "Clean input");
    addSwitch ("followNotes", "Follow notes");
}

void CrushView::refresh()
{
    DeviceView::refresh();
    wave.refresh();

    const bool isSampled = device.value ("rate") < 47999.0f;
    for (auto* id : { "jitter", "smooth", "cleanInput", "followNotes" }) setUsed (id, isSampled);
}

void CrushView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (196).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    auto choices = area.removeFromTop (size::controlHeight);
    place ("scale", choices.removeFromLeft (146));
    place ("followNotes", choices.removeFromRight (88));
    choices.removeFromRight (size::gap);
    place ("cleanInput", choices.removeFromRight (80));
    area.removeFromTop (6);
    wave.setBounds (area);

    addHeading ("Level steps", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "drive", "bits", "dither" });
    right.removeFromTop (6);
    addHeading ("Sampling", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "rate", "jitter", "smooth" });
    right.removeFromTop (12);
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "highCut", "mix", "output" });
}
}
