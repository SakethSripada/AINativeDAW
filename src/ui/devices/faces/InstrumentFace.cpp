#include "InstrumentFace.h"
#include "sampled/InstrumentDevice.h"

namespace daw::ui
{
namespace instrument = sampled::instrument;

InstrumentFace::InstrumentFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    for (auto* c : std::initializer_list<juce::Component*> { &stage, &picker, &keys }) addAndMakeVisible (c);
    addKnobs ({ { "tone", "Tone" }, { "dynamics", "Touch" }, { "releaseScale", "Ring out" }, { "attack", "Soft start" }, { "humanize", "Humanize" }, { "start", "Skip start" },
                { "vibrato", "Vibrato" }, { "vibratoRate", "Rate" }, { "transpose", "Transpose" }, { "tune", "Tune" }, { "pan", "Pan" },
                { "c1", "1" }, { "c2", "2" }, { "c3", "3" }, { "c4", "4" }, { "c5", "5" }, { "c6", "6" }, { "c7", "7" }, { "c8", "8" } });
    addSegments ("voiceMode");
    addSlider ("glideTime", "Glide");
    addSlider ("voices", "Most at once");
}

/** Those of the sound that plays. A sound without any leaves them gray. */
void InstrumentFace::showControls()
{
    const auto* processor = device.processor<sampled::InstrumentDevice>();
    const auto sound = processor != nullptr ? processor->sound() : nullptr;
    std::vector<std::string> now;
    if (sound != nullptr)
        for (auto& control : sound->controls)
            if (now.size() < instrument::numControls) now.push_back (control.name);

    const bool isNew = std::exchange (controls, now) != now;
    for (std::size_t i = 0; i < instrument::numControls; ++i)
    {
        const auto id = instrument::parameterTable[instrument::c1 + i].id;
        knob (id).setLabel (i < controls.size() ? toJuce (controls[i]) : juce::String (i + 1));
        setUsed (id, i < controls.size());
    }
    if (sound != nullptr) keys.setRange (sound->lowestKey, sound->highestKey);
    else                  keys.setRange (0, 127);
    if (isNew) resized();
}

void InstrumentFace::refresh()
{
    picker.refresh();
    DeviceFace::refresh();
    showControls();
    setUsed ("glideTime", device.choice ("voiceMode") != (int) instrument::Voicing::poly);
    setUsed ("vibratoRate", device.value ("vibrato") > 0.0f);
}

/** The knobs that suit every instrument, then as many of the sound's own as there is room for. */
void InstrumentFace::putRow (juce::Rectangle<int> row, Knob::Size size)
{
    std::vector<std::string_view> ids { "tone", "dynamics", "releaseScale", "attack", "humanize" };
    for (std::size_t i = 0; i < juce::jmin<std::size_t> (3, controls.size()); ++i) ids.push_back (instrument::parameterTable[instrument::c1 + i].id);
    if (controls.empty()) for (auto* id : { "vibrato", "transpose", "tune" }) ids.push_back (id);
    const int count = (int) ids.size();
    for (int i = 0; i < count; ++i) putKnob (ids[(std::size_t) i], row.getX() + row.getWidth() * (2 * i + 1) / (2 * count), row.getY(), size, juce::jmin (90, row.getWidth() / count));
}

void InstrumentFace::layOut (Page page, juce::Point<int> size)
{
    const auto putStage = [this] (juce::Rectangle<int> area)
    {
        putComponent (stage, area);
        putComponent (picker, juce::Rectangle<int> (juce::jmin (220, area.getWidth() / 3 + 30), 24).withPosition (area.getX() + 14, area.getBottom() - 34));
        picker.toFront (false);
    };

    if (page == Page::docked)
    {
        const int extra = size.y - 300;
        putStage ({ 8, 38, size.x - 16, 156 + extra });
        putRow ({ 8, 264 + extra, size.x - 16, 0 }, Knob::Size::medium);
        return;
    }

    if (page == Page::simple)
    {
        putStage ({ 12, 48, 856, 290 });
        putRow ({ 12, 422, 856, 0 }, Knob::Size::large);
        putComponent (keys, { 12, 458, 856, 64 });
        return;
    }

    putStage ({ 12, 48, 856, 160 });
    putGroup ({ 12, 218, 420, 96 }, "How it is played");
    putKnobs ({ 16, 290, 412, 0 }, Knob::Size::medium, { "dynamics", "humanize", "attack", "start", "releaseScale" });
    putGroup ({ 442, 218, 426, 96 }, "Controls of this sound");
    putKnobs ({ 446, 290, 418, 0 }, Knob::Size::medium, { "c1", "c2", "c3", "c4", "c5", "c6", "c7", "c8" });
    putGroup ({ 12, 324, 420, 96 }, "Tone and pitch");
    putKnobs ({ 16, 396, 412, 0 }, Knob::Size::medium, { "tone", "vibrato", "vibratoRate", "transpose", "tune", "pan" });
    putGroup ({ 442, 324, 426, 96 }, "Voices");
    put ("voiceMode", { 454, 356, 180, 24 });
    put ("glideTime", { 654, 352, 200, ParameterSlider::height });
    put ("voices", { 654, 382, 200, ParameterSlider::height });
    putComponent (keys, { 12, 430, 856, 94 });
}
}
