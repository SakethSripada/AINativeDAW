#include "KitPages.h"
#include "model/MusicalKey.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
namespace kit = dsp::kit;

namespace
{
constexpr std::array knobs { std::pair { "transpose", "Transpose" }, std::pair { "length", "Length" }, std::pair { "snap", "Snap" }, std::pair { "body", "Body" }, std::pair { "noise", "Noise" },
                             std::pair { "brightness", "Bright" }, std::pair { "drive", "Drive" }, std::pair { "pan", "Pan" }, std::pair { "level", "Level" } };

juce::String nameOf (std::size_t pad)       { return toJuce (kit::pads[pad].name); }
std::string idOf (std::size_t pad, const char* name)       { return std::string (kit::pads[pad].id) + "." + name; }
}

PadPage::PadPage (ShownDevice& d, std::size_t p) : PrefixedPage (d, std::string (kit::pads[p].id) + "."), pad (p), hit (d, p)
{
    addAndMakeVisible (hit);
    addChoice (id ("model"));
    addChoice (id ("choke"), "Choke");
    for (auto [name, label] : knobs) addKnob (name, label);
}

void PadPage::Hit::copySettings (dsp::DrumDevice& copy) const
{
    using D = dsp::drum::Parameter;
    constexpr std::array<D, kit::choke> own { D::model, D::transpose, D::length, D::snap, D::body, D::noise, D::brightness, D::drive, D::pan, D::level };
    for (std::size_t i = 0; i < own.size(); ++i) copy.setParameter (own[i], device.value ((int) kit::of (pad, (kit::PadParameter) i)));
    copy.setParameter (D::tune, device.value ((int) kit::tune));
    copy.setParameter (D::width, device.value ((int) kit::width));
}

void PadPage::refresh()
{
    ControlGroup::refresh();
    hit.refresh();
}

void PadPage::placeKnobRow (juce::Rectangle<int> row, Knob::Size size, std::initializer_list<const char*> names)
{
    const int each = row.getWidth() / (int) names.size();
    for (auto* name : names)
    {
        knob (id (name)).setFaceSize (size);
        place (id (name), row.removeFromLeft (each).withHeight (ParameterKnob::heightFor (size)));
    }
}

void PadPage::resized()
{
    auto area = getLocalBounds();

    if (area.getHeight() < 300)
    {
        auto top = area.removeFromTop (size::controlHeight).withTrimmedLeft (92);
        place (id ("model"), top.removeFromLeft (120));
        place (id ("choke"), top.removeFromRight (100));
        area.removeFromTop (6);
        placeKnobRow (area.removeFromBottom (ParameterKnob::heightFor (Knob::Size::normal)), Knob::Size::normal, { "transpose", "drive", "pan", "level" });
        area.removeFromBottom (4);
        placeKnobRow (area.removeFromBottom (ParameterKnob::heightFor (Knob::Size::normal)), Knob::Size::normal, { "length", "snap", "body", "noise", "brightness" });
        area.removeFromBottom (6);
        hit.setBounds (area);
        return;
    }

    area.removeFromTop (26);
    const int small = ParameterKnob::heightFor (Knob::Size::medium);
    placeKnobRow (area.removeFromBottom (small), Knob::Size::medium, { "brightness", "drive", "pan" });
    area.removeFromBottom (5);
    placeKnobRow (area.removeFromBottom (small), Knob::Size::medium, { "snap", "body", "noise" });
    area.removeFromBottom (6);
    placeKnobRow (area.removeFromBottom (ParameterKnob::heightFor (Knob::Size::large)), Knob::Size::large, { "transpose", "length", "level" });
    area.removeFromBottom (10);
    auto choices = area.removeFromBottom (size::controlHeight);
    place (id ("choke"), choices.removeFromRight (104));
    choices.removeFromRight (10);
    place (id ("model"), choices);
    area.removeFromBottom (8);
    hit.setBounds (area);
}

void PadPage::paint (juce::Graphics& g)
{
    ControlGroup::paint (g);
    const juce::Rectangle<int> line (0, 0, getWidth(), size::controlHeight);
    g.setColour (color::text);
    drawText (g, nameOf (pad), getHeight() < 300 ? TextStyle::strong : TextStyle::body, line.withWidth (getHeight() < 300 ? 88 : getWidth() - 40));
    if (getHeight() < 300) return;
    g.setColour (color::text2);
    drawText (g, pitchName (kit::pads[pad].key), TextStyle::body, line, juce::Justification::centredRight);
}

//==============================================================================
DrumTable::DrumTable (ShownDevice& d) : ControlGroup (d)
{
    for (std::size_t pad = 0; pad < kit::numPads; ++pad)
    {
        addChoice (idOf (pad, "model"));
        addChoice (idOf (pad, "choke"));
        for (auto& k : knobs) addSlider (idOf (pad, k.first), "");
    }
}

juce::Rectangle<int> DrumTable::rowOf (int pad) const
{
    const int height = getHeight() - headerHeight, top = headerHeight + pad * height / (int) kit::numPads;
    return { 0, top, getWidth(), headerHeight + (pad + 1) * height / (int) kit::numPads - top };
}

void DrumTable::resized()
{
    for (std::size_t pad = 0; pad < kit::numPads; ++pad)
    {
        auto row = rowOf ((int) pad).withTrimmedBottom (2).withTrimmedLeft (nameWidth);
        place (idOf (pad, "model"), row.removeFromLeft (soundWidth));
        row.removeFromLeft (3);
        place (idOf (pad, "choke"), row.removeFromLeft (chokeWidth));
        row.removeFromLeft (6);
        std::vector<std::string> ids;
        for (auto& k : knobs) ids.push_back (idOf (pad, k.first));
        shareRow (row, ids, 3);
    }
}

void DrumTable::paint (juce::Graphics& g)
{
    for (std::size_t pad = 0; pad < kit::numPads; ++pad)
    {
        const auto row = rowOf ((int) pad);
        g.setColour (juce::Colours::black.withAlpha (0.13f));
        if (pad % 2 == 1) g.fillRect (row.translated (0, -1));
        g.setColour (color::text);
        drawText (g, nameOf (pad), TextStyle::small, row.withWidth (nameWidth - 4).withTrimmedLeft (6).withTrimmedBottom (2));
    }

    g.setColour (device.look().heading());
    const auto heading = [&] (const char* text, const std::string& id) { drawText (g, text, TextStyle::smallStrong, control (id).getBounds().withY (0).withHeight (headerHeight - 2)); };
    drawText (g, "Drum", TextStyle::smallStrong, { 6, 0, nameWidth, headerHeight - 2 });
    heading ("Sound", idOf (0, "model"));
    heading ("Choke", idOf (0, "choke"));
    for (auto [name, label] : knobs) heading (label, idOf (0, name));
}
}
