#include "InstrumentView.h"
#include "sampled/InstrumentDevice.h"

namespace daw::ui
{
void SoundControls::refresh()
{
    const auto* instrument = device.processor<sampled::InstrumentDevice>();
    const auto sound = instrument != nullptr ? instrument->sound() : nullptr;
    std::vector<std::string> wanted;
    if (sound != nullptr)
        for (auto& control : sound->controls)
            if (wanted.size() < sampled::instrument::numControls) wanted.push_back (control.name);

    if (std::exchange (names, wanted) != wanted)
    {
        knobs.clear();
        for (std::size_t i = 0; i < names.size(); ++i)
        {
            const auto id = sampled::instrument::parameterTable[sampled::instrument::c1 + i].id;
            knobs.push_back (std::make_unique<ParameterKnob> (device, id, toJuce (names[i])));
            addAndMakeVisible (*knobs.back());
        }
        resized();
    }

    for (auto& knob : knobs)
    {
        knob->setArcColour (device.colour());
        knob->refresh();
    }
}

void SoundControls::resized()
{
    const int inRow = std::max (1, getWidth() / ParameterKnob::cellWidth);
    for (int i = 0; i < (int) knobs.size(); ++i)
        knobs[(std::size_t) i]->setBounds ((i % inRow) * ParameterKnob::cellWidth, (i / inRow) * (ParameterKnob::cellHeight + 2), ParameterKnob::cellWidth, ParameterKnob::cellHeight);
}

//==============================================================================
InstrumentView::InstrumentView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (picker);
    addAndMakeVisible (controls);
    addKnobs ({ { "dynamics", "Dynamics" }, { "humanise", "Humanise" }, { "start", "Start" }, { "attack", "Attack" }, { "releaseScale", "Release" }, { "tone", "Tone" },
                { "vibrato", "Vibrato" }, { "vibratoRate", "Rate" }, { "transpose", "Transpose" }, { "tune", "Tune" }, { "pan", "Pan" }, { "level", "Level" } });
    addChoice ("voiceMode", "Voices");
    addSlider ("glideTime", "Glide");
    addSlider ("voices", "Polyphony");
}

void InstrumentView::refresh()
{
    DeviceView::refresh();
    picker.refresh();
    controls.refresh();
    setUsed ("glideTime", device.choice ("voiceMode") != (int) sampled::instrument::Voicing::poly);
    setUsed ("vibratoRate", device.value ("vibrato") > 0.0f);
}

void InstrumentView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (336);
    area.removeFromRight (columnGap);

    controls.setBounds (area.removeFromBottom (2 * ParameterKnob::cellHeight + 2));
    area.removeFromBottom (8);
    picker.setBounds (area);

    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "dynamics", "humanise", "start", "attack", "releaseScale", "tone" });
    right.removeFromTop (14);
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "vibrato", "vibratoRate", "transpose", "tune", "pan", "level" });
    right.removeFromTop (18);

    place ("voiceMode", right.removeFromTop (size::controlHeight).withWidth (160));
    right.removeFromTop (10);
    shareRow (right.removeFromTop (ParameterSlider::height), { "glideTime", "voices" }, 16);
}
}
