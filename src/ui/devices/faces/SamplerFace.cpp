#include "SamplerFace.h"
#include "dsp/devices/sampler/SamplerParameters.h"

namespace daw::ui
{
SamplerFace::SamplerFace (std::unique_ptr<ShownDevice> d)
    : DeviceFace (std::move (d)), tabs ("Part of the settings", { { Icon::none, "Sample", "The sample, its pitch and its level", {} }, { Icon::none, "Filter and pitch", "What changes during a note", {} },
                                                                  { Icon::none, "Movement and notes", "LFOs, and which notes sound at once", {} } })
{
    for (auto* c : std::initializer_list<juce::Component*> { &bar, &waveform, &ways, &keys, &level, &filter, &pitch, &tabs, &findRoot }) addAndMakeVisible (c);
    addKnobs ({ { "start", "Start" }, { "end", "End" }, { "loopStart", "Loop start" }, { "loopEnd", "Loop end" }, { "loopCrossfade", "Crossfade" },
                { "attack", "Attack" }, { "hold", "Hold" }, { "decay", "Decay" }, { "sustain", "Sustain" }, { "release", "Release" }, { "velocity", "Velocity" },
                { "cutoff", "Brightness" }, { "resonance", "Reso" }, { "keyTracking", "Key track" }, { "filterAmount", "Envelope" },
                { "filterAttack", "Attack" }, { "filterDecay", "Decay" }, { "filterSustain", "Sustain" }, { "filterRelease", "Release" },
                { "transpose", "Transpose" }, { "tune", "Tune" }, { "pitchAmount", "Amount" }, { "pitchAttack", "Attack" }, { "pitchDecay", "Decay" },
                { "glideTime", "Glide" }, { "glideCurve", "Bend" }, { "pan", "Pan" }, { "level", "Level" },
                { "lfo1.rate", "Rate" }, { "lfo1.amount", "Amount" }, { "lfo2.rate", "Rate" }, { "lfo2.amount", "Amount" } });
    addSlider ("root", "Root");
    addSlider ("voices", "Notes at once");
    addSlider ("chokeGroup", "Choke group");
    addSlider ("chokeFade", "Choke fade");
    for (auto [id, label] : { std::pair { "mode", "Mode" }, std::pair { "loopMode", "Loop" }, std::pair { "voiceMode", "Voices" }, std::pair { "filterType", "Filter" }, std::pair { "glideMode", "Glide" },
                              std::pair { "lfo1.shape", "Shape" }, std::pair { "lfo2.shape", "Shape" }, std::pair { "lfo1.target", "Moves" }, std::pair { "lfo2.target", "Moves" } })
    {
        addChoice (id, label);
        dynamic_cast<ParameterChoice&> (control (id)).setLabelWidth (46);
    }
    addSwitch ("reverse", "Reverse");
    addSwitch ("normalize", "Normalize");

    findRoot.setTooltip ("Find root\t\nSets Root and Tune to the pitch of the sample, so that it plays in tune");
    findRoot.onClick = [this] { device.workspace.run ("Find root", "sampler.findRoot(" + toJuce (Ref { Kind::device, device.number }.toString()) + ")"); };
    tabs.onChange = [this] (int) { resized(); refresh(); };
}

void SamplerFace::showPart (int part)
{
    tabs.setSelected (part);
    resized();
}

void SamplerFace::refresh()
{
    DeviceFace::refresh();
    bar.refresh();
    ways.refresh();
    keys.setRoot (juce::roundToInt (device.value ("root")));
    findRoot.setEnabled (waveform.fileName().isNotEmpty());

    const bool isLooped = device.choice ("loopMode") != (int) dsp::sampler::LoopMode::off, isFiltered = device.choice ("filterType") != 0;
    for (auto* id : { "loopStart", "loopEnd", "loopCrossfade" }) setUsed (id, isLooped);
    for (auto* id : { "cutoff", "resonance", "keyTracking", "filterAmount" }) setUsed (id, isFiltered);
    for (auto* id : { "filterAttack", "filterDecay", "filterSustain", "filterRelease" }) setUsed (id, isFiltered && device.value ("filterAmount") != 0.0f);
    for (auto* id : { "pitchAttack", "pitchDecay" }) setUsed (id, device.value ("pitchAmount") != 0.0f);
    for (auto* id : { "glideTime", "glideCurve" }) setUsed (id, device.choice ("glideMode") != 0);
    setUsed ("voices", device.choice ("voiceMode") == 0);
    setUsed ("chokeFade", device.value ("chokeGroup") > 0.5f);
}

void SamplerFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        const int extra = size.y - 300;
        putComponent (bar, { 10, 36, size.x - 18, 22 });
        putComponent (waveform, { 8, 62, size.x - 16, 132 + extra });
        putKnobs ({ 8, 264 + extra, size.x - 16, 0 }, Knob::Size::medium, { "start", "end", "attack", "release", "cutoff", "transpose", "glideTime", "level" });
        return;
    }

    if (page == Page::simple)
    {
        putComponent (bar, { 14, 46, 854, 24 });
        putComponent (waveform, { 12, 76, 856, 234 });
        putComponent (ways, { 12, 322, 216, 84 });
        putKnobs ({ 240, 396, 628, 0 }, Knob::Size::large, { "start", "attack", "release", "cutoff", "transpose", "glideTime" });
        put ("root", { 12, 427, 130, ParameterSlider::height });
        putComponent (findRoot, { 152, 424, 76, 24 });
        put ("filterType", { 678, 424, 190, 24 });
        putComponent (keys, { 12, 460, 856, 62 });
        return;
    }

    putComponent (tabs, { 12, 46, tabs.idealWidth(), 24 });
    putComponent (bar, { 24 + tabs.idealWidth(), 46, 844 - tabs.idealWidth(), 24 });
    putComponent (waveform, { 12, 76, 856, 150 });
    switch ((Part) tabs.getSelected())
    {
        case sound:             return layOutSound();
        case filterAndPitch:    return layOutFilterAndPitch();
        case movement:          return layOutMovement();
        case numPages:          break;
    }
}

void SamplerFace::layOutSound()
{
    putGroup ({ 12, 236, 440, 174 }, "Sample");
    put ("mode", { 24, 264, 180, 24 });
    put ("loopMode", { 214, 264, 200, 24 });
    put ("reverse", { 24, 296, 86, 22 });
    put ("normalize", { 118, 296, 86, 22 });
    putKnobs ({ 16, 384, 432, 0 }, Knob::Size::medium, { "start", "end", "loopStart", "loopEnd", "loopCrossfade" });
    putGroup ({ 12, 420, 440, 104 }, "Pitch");
    put ("root", { 24, 452, 130, ParameterSlider::height });
    putComponent (findRoot, { 24, 482, 130, 24 });
    putKnobs ({ 176, 498, 180, 0 }, Knob::Size::medium, { "transpose", "tune" });
    putGroup ({ 462, 236, 406, 288 }, "Level over time");
    putComponent (level, { 472, 262, 386, 160 });
    putKnobs ({ 466, 498, 398, 0 }, Knob::Size::medium, { "attack", "hold", "decay", "sustain", "release", "velocity" });
}

void SamplerFace::layOutFilterAndPitch()
{
    putGroup ({ 12, 236, 520, 288 }, "Filter over time");
    put ("filterType", { 22, 262, 190, 24 });
    putComponent (filter, { 22, 294, 500, 128 });
    putKnobs ({ 14, 498, 516, 0 }, Knob::Size::medium, { "cutoff", "resonance", "keyTracking", "filterAmount", "filterAttack", "filterDecay", "filterSustain", "filterRelease" });
    putGroup ({ 542, 236, 326, 170 }, "Pitch over time");
    putComponent (pitch, { 552, 262, 120, 134 });
    putKnobs ({ 676, 368, 188, 0 }, Knob::Size::medium, { "pitchAmount", "pitchAttack", "pitchDecay" });
    putGroup ({ 542, 416, 326, 108 }, "Slide between notes");
    put ("glideMode", { 552, 452, 150, 24 });
    putKnobs ({ 712, 498, 150, 0 }, Knob::Size::medium, { "glideTime", "glideCurve" });
}

void SamplerFace::layOutMovement()
{
    const auto lfo = [this] (int x, const char* title, std::array<std::string_view, 4> ids)
    {
        putGroup ({ x, 236, 270, 288 }, title);
        put (ids[0], { x + 14, 268, 200, 24 });
        put (ids[1], { x + 14, 302, 200, 24 });
        putKnobs ({ x + 14, 440, 242, 0 }, Knob::Size::large, { ids[2], ids[3] });
    };
    lfo (12, "LFO 1", { "lfo1.shape", "lfo1.target", "lfo1.rate", "lfo1.amount" });
    lfo (292, "LFO 2", { "lfo2.shape", "lfo2.target", "lfo2.rate", "lfo2.amount" });
    putGroup ({ 572, 236, 296, 288 }, "Notes");
    put ("voiceMode", { 586, 268, 200, 24 });
    int y = 306;
    for (auto* id : { "voices", "chokeGroup", "chokeFade" })
    {
        put (id, { 586, y, 268, ParameterSlider::height });
        y += 28;
    }
    putKnob ("pan", 626, 498, Knob::Size::medium, 72);
}
}
