#include "SamplerView.h"
#include "dsp/devices/sampler/SamplerParameters.h"

namespace daw::ui
{
using dsp::sampler::LoopMode;

std::vector<DeviceDisplay::Handle> SamplerWave::handles() const
{
    if (sample == nullptr) return {};
    const auto line = [&] (const char* name, const char* id) { return Handle { name, { xOf (value (id)), 0.0f }, positionAxis (id), {}, true }; };

    std::vector<Handle> result { line ("Start", "start"), line ("End", "end") };
    if (device.choice ("loopMode") != (int) LoopMode::off)
    {
        // Points at the bottom, so that they can be told from the ends and taken when they are in the same place.
        const auto point = [&] (const char* name, const char* id) { return Handle { name, { xOf (value (id)), (float) getHeight() - 8.0f }, positionAxis (id), {} }; };
        result.push_back (point ("Loop start", "loopStart"));
        result.push_back (point ("Loop end", "loopEnd"));
    }

    return result;
}

void SamplerWave::drawSample (juce::Graphics& g, const SampleOutline& wave)
{
    const auto area = getLocalBounds().toFloat().reduced (0.0f, 6.0f);
    const int from = juce::roundToInt (xOf (value ("start"))), to = juce::roundToInt (xOf (value ("end")));
    const float gain = device.isOn ("normalise") && sample->peak() > 0.0f ? 1.0f / sample->peak() : 1.0f;

    if (device.choice ("loopMode") != (int) LoopMode::off)
    {
        g.setColour (device.colour().withAlpha (0.16f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOf (value ("loopStart")), 0.0f, xOf (value ("loopEnd")), (float) getHeight()));
    }

    g.setColour (colour::thumb);
    wave.draw (g, area, 0, from, gain);
    wave.draw (g, area, juce::jmax (from, to), getWidth(), gain);
    g.setColour (device.colour());
    wave.draw (g, area, from, to, gain);
}

//==============================================================================
class SamplerView::Page : public ControlGroup
{
public:
    using ControlGroup::ControlGroup;

protected:
    juce::Rectangle<int> drawingArea() const            { return getLocalBounds().withHeight (108); }
    juce::Rectangle<int> row (int index) const          { return { 0, 116 + index * (ParameterKnob::cellHeight + 2), getWidth(), ParameterKnob::cellHeight }; }
};

class SamplerView::LevelPage final : public Page
{
public:
    explicit LevelPage (ShownDevice& d) : Page (d)
    {
        addAndMakeVisible (envelope);
        addKnobs ({ { "attack", "Attack" }, { "hold", "Hold" }, { "decay", "Decay" }, { "sustain", "Sustain" }, { "release", "Release" }, { "velocity", "Velocity" } });
    }

    void refresh() override                             { ControlGroup::refresh(); envelope.refresh(); }
    void resized() override
    {
        envelope.setBounds (drawingArea());
        placeKnobs (row (0), { "attack", "hold", "decay", "sustain", "release", "velocity" });
    }

private:
    EnvelopeEditor envelope { device, { {}, "attack", "hold", "decay", "sustain", "release", {}, {} } };
};

class SamplerView::FilterPage final : public Page
{
public:
    explicit FilterPage (ShownDevice& d) : Page (d)
    {
        addAndMakeVisible (envelope);
        addChoice ("filterType");
        addKnobs ({ { "cutoff", "Cutoff" }, { "resonance", "Reso" }, { "keyTracking", "Key track" }, { "filterAmount", "Envelope" },
                    { "filterAttack", "Attack" }, { "filterDecay", "Decay" }, { "filterSustain", "Sustain" }, { "filterRelease", "Release" } });
    }

    void refresh() override
    {
        ControlGroup::refresh();
        envelope.refresh();
        const bool isOn = device.choice ("filterType") != 0;
        for (auto* id : { "cutoff", "resonance", "keyTracking", "filterAmount" }) setUsed (id, isOn);
        for (auto* id : { "filterAttack", "filterDecay", "filterSustain", "filterRelease" }) setUsed (id, isOn && value ("filterAmount") != 0.0f);
    }

    void resized() override
    {
        auto top = getLocalBounds().withHeight (90);
        place ("filterType", top.removeFromTop (size::controlHeight).withWidth (130));
        envelope.setBounds (top.withTrimmedTop (6));
        placeKnobs ({ 0, 96, getWidth(), ParameterKnob::cellHeight }, { "cutoff", "resonance", "keyTracking", "filterAmount" });
        placeKnobs ({ 0, 160, getWidth(), ParameterKnob::cellHeight }, { "filterAttack", "filterDecay", "filterSustain", "filterRelease" });
    }

private:
    EnvelopeEditor envelope { device, { {}, "filterAttack", {}, "filterDecay", "filterSustain", "filterRelease", {}, {} } };
    float value (const char* id) const                  { return device.value (id); }
};

class SamplerView::PitchPage final : public Page
{
public:
    explicit PitchPage (ShownDevice& d) : Page (d)
    {
        addAndMakeVisible (envelope);
        addKnobs ({ { "pitchAmount", "Amount" }, { "pitchAttack", "Attack" }, { "pitchDecay", "Decay" }, { "glideTime", "Glide" }, { "glideCurve", "Curve" } });
        addChoice ("glideMode", "Glide");
    }

    void refresh() override
    {
        ControlGroup::refresh();
        envelope.refresh();
        for (auto* id : { "pitchAttack", "pitchDecay" }) setUsed (id, device.value ("pitchAmount") != 0.0f);
        for (auto* id : { "glideTime", "glideCurve" }) setUsed (id, device.choice ("glideMode") != 0);
    }

    void resized() override
    {
        envelope.setBounds (getLocalBounds().withHeight (84));
        placeKnobs ({ 0, 92, getWidth(), ParameterKnob::cellHeight }, { "pitchAmount", "pitchAttack", "pitchDecay" });
        placeKnobs ({ getWidth() / 2, 160, getWidth() / 2, ParameterKnob::cellHeight }, { "glideTime", "glideCurve" });
        place ("glideMode", { 4, 168, getWidth() / 2 - 14, size::controlHeight });
    }

private:
    EnvelopeEditor envelope { device, { {}, "pitchAttack", {}, "pitchDecay", {}, {}, {}, {} } };
};

class SamplerView::LfoPage final : public Page
{
public:
    explicit LfoPage (ShownDevice& d) : Page (d)
    {
        addKnobs ({ { "lfo1.rate", "Rate" }, { "lfo1.amount", "Amount" }, { "lfo2.rate", "Rate" }, { "lfo2.amount", "Amount" } });
        for (auto* id : { "lfo1.shape", "lfo2.shape" }) addChoice (id, "Shape");
        for (auto* id : { "lfo1.target", "lfo2.target" }) addChoice (id, "Moves");
    }

    void resized() override
    {
        clearHeadings();
        placeLfo ("LFO 1", getLocalBounds().withHeight (100), { "lfo1.shape", "lfo1.target", "lfo1.rate", "lfo1.amount" });
        placeLfo ("LFO 2", getLocalBounds().withTrimmedTop (108).withHeight (100), { "lfo2.shape", "lfo2.target", "lfo2.rate", "lfo2.amount" });
    }

private:
    void placeLfo (const char* heading, juce::Rectangle<int> area, std::array<std::string_view, 4> ids)
    {
        addHeading (heading, area.removeFromTop (headingHeight + 4));
        auto knobs = area.removeFromRight (150);
        placeKnobs (knobs, { ids[2], ids[3] });
        area.removeFromRight (10);

        for (int i : { 0, 1 })
        {
            dynamic_cast<ParameterChoice&> (control (ids[(std::size_t) i])).setLabelWidth (46);
            place (ids[(std::size_t) i], area.removeFromTop (size::controlHeight));
            area.removeFromTop (6);
        }
    }
};

class SamplerView::NotesPage final : public Page
{
public:
    explicit NotesPage (ShownDevice& d) : Page (d)
    {
        addChoice ("voiceMode", "Voices");
        addSlider ("voices", "Notes at once");
        addSlider ("chokeGroup", "Choke group");
        addSlider ("chokeFade", "Choke fade");
    }

    void refresh() override
    {
        ControlGroup::refresh();
        setUsed ("voices", device.choice ("voiceMode") == 0);
        setUsed ("chokeFade", device.value ("chokeGroup") > 0.5f);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        for (auto* id : { "voiceMode", "voices", "chokeGroup", "chokeFade" })
        {
            place (id, area.removeFromTop (id == std::string_view ("voiceMode") ? size::controlHeight : ParameterSlider::height));
            area.removeFromTop (8);
        }
    }
};

//==============================================================================
SamplerView::SamplerView (std::unique_ptr<ShownDevice> d)
    : DeviceView (std::move (d)), tabs ("Page", { { Icon::none, "Level", "Level", {} }, { Icon::none, "Filter", "Filter", {} }, { Icon::none, "Pitch", "Pitch", {} },
                                                  { Icon::none, "LFOs", "LFOs", {} }, { Icon::none, "Notes", "Notes", {} } })
{
    for (auto* c : std::initializer_list<juce::Component*> { &bar, &waveform, &tabs, &findRoot }) addAndMakeVisible (c);
    addChoice ("mode");
    addChoice ("loopMode", "Loop");
    addSwitch ("reverse", "Reverse");
    addSwitch ("normalise", "Normalise");
    addKnobs ({ { "root", "Root" }, { "transpose", "Transpose" }, { "tune", "Tune" }, { "loopCrossfade", "Crossfade" }, { "pan", "Pan" }, { "level", "Level" } });

    pages.push_back (std::make_unique<LevelPage> (device));
    pages.push_back (std::make_unique<FilterPage> (device));
    pages.push_back (std::make_unique<PitchPage> (device));
    pages.push_back (std::make_unique<LfoPage> (device));
    pages.push_back (std::make_unique<NotesPage> (device));
    for (auto& p : pages) addChildComponent (*p);
    findRoot.setTooltip ("Find root\t\nSets Root and Tune to the pitch of the sample, so that it plays in tune");
    findRoot.onClick = [this] { device.workspace.run ("Find root", "sampler.findRoot(" + toJuce (Ref { Kind::device, device.number }.toString()) + ")"); };
    tabs.onChange = [this] (int page) { showPage (page); };
    showPage (0);
}

void SamplerView::showPage (int shown)
{
    tabs.setSelected (shown);
    for (std::size_t i = 0; i < pages.size(); ++i) pages[i]->setVisible ((int) i == shown);
}

SamplerView::~SamplerView() = default;

void SamplerView::refresh()
{
    DeviceView::refresh();
    bar.refresh();
    waveform.refresh();
    findRoot.setEnabled (waveform.fileName().isNotEmpty());
    setUsed ("loopCrossfade", device.choice ("loopMode") != (int) LoopMode::off);
    for (auto& p : pages) if (p->isVisible()) p->refresh();
}

void SamplerView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (340);
    area.removeFromRight (columnGap);

    tabs.setBounds (right.removeFromTop (size::controlHeight).withWidth (tabs.idealWidth()));
    right.removeFromTop (6);
    for (auto& p : pages) p->setBounds (right);

    auto top = area.removeFromTop (size::controlHeight);
    findRoot.setBounds (top.removeFromRight (findRoot.idealWidth()));
    bar.setBounds (top.withTrimmedRight (size::gap));
    area.removeFromTop (6);
    auto knobs = area.removeFromBottom (ParameterKnob::cellHeight);
    area.removeFromBottom (8);
    auto choices = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (6);
    waveform.setBounds (area);

    place ("mode", choices.removeFromLeft (100));
    choices.removeFromLeft (10);
    place ("loopMode", choices.removeFromLeft (150));
    choices.removeFromLeft (10);
    place ("reverse", choices.removeFromLeft (66));
    choices.removeFromLeft (size::gap);
    place ("normalise", choices.removeFromLeft (80));
    placeKnobs (knobs, { "root", "transpose", "tune", "loopCrossfade", "pan", "level" });
}
}
