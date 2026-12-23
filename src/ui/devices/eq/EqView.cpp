#include "EqView.h"

namespace daw::ui
{
using dsp::eq::BandType;

EqBandPanel::EqBandPanel (ShownDevice& d, int b) : ControlGroup (d), band (b)
{
    addChoice (idOf ("type"));
    addSwitch (idOf ("solo"), "Solo");
    addKnobs ({ { idOf ("freq"), "Freq" }, { idOf ("gain"), "Gain" }, { idOf ("q"), "Q" },
                { idOf ("dynamicRange"), "Dynamic" }, { idOf ("threshold"), "Threshold" } });
    addSwitch (idOf ("autoThreshold"), "Auto");
    addSlider (idOf ("attack"), "Attack");
    addSlider (idOf ("release"), "Release");
    addChoice (idOf ("detector"), "Listen to");
    addChoice (idOf ("slope"));
    addChoice (idOf ("channel"));

    for (auto* p : { "freq", "gain", "q", "dynamicRange", "threshold" }) knob (idOf (p)).setArcColour (EqGraph::colourOf (band));
    refresh();
}

void EqBandPanel::refresh()
{
    ControlGroup::refresh();

    const auto type = (BandType) device.choice (idOf ("type"));
    const bool isCut = type == BandType::lowCut || type == BandType::highCut;
    const bool canMove = hasGain (type), isDynamic = canMove && device.value (idOf ("dynamicRange")) != 0.0f, isAutomatic = device.isOn (idOf ("autoThreshold"));
    setUsed (idOf ("gain"), canMove);
    setUsed (idOf ("slope"), isCut);
    setUsed (idOf ("dynamicRange"), canMove);
    setUsed (idOf ("threshold"), isDynamic && ! isAutomatic);
    for (auto* p : { "autoThreshold", "attack", "release", "detector" }) setUsed (idOf (p), isDynamic);
}

/** Over the graph the wheel turns Q, and with Alt the dynamic range. */
void EqBandPanel::wheel (const juce::MouseEvent& e, const juce::MouseWheelDetails& details)
{
    auto& target = knob (idOf (e.mods.isAltDown() ? "dynamicRange" : "q")).face();
    if (target.isEnabled()) target.mouseWheelMove (e.getEventRelativeTo (&target), details);
}

void EqBandPanel::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (size::controlHeight).withTrimmedLeft (26);
    place (idOf ("solo"), top.removeFromRight (44));
    place (idOf ("type"), top.withTrimmedRight (size::gap));
    area.removeFromTop (8);

    placeKnobs (area.removeFromTop (ParameterKnob::cellHeight), { idOf ("freq"), idOf ("gain"), idOf ("q") });
    area.removeFromTop (4);
    auto second = area.removeFromTop (ParameterKnob::cellHeight);
    placeKnobs (second, { idOf ("dynamicRange"), idOf ("threshold"), "" });
    place (idOf ("autoThreshold"), second.removeFromRight (width / 3).withSizeKeepingCentre (50, size::controlHeight).withY (second.getY() + 7));
    area.removeFromTop (2);

    auto times = area.removeFromTop (ParameterSlider::height);
    place (idOf ("attack"), times.removeFromLeft (width / 2 - 2));
    place (idOf ("release"), times.withTrimmedLeft (4));
    area.removeFromTop (size::gap);
    place (idOf ("detector"), area.removeFromTop (size::controlHeight));
    area.removeFromTop (size::gap);

    auto last = area.removeFromTop (size::controlHeight);
    place (idOf ("slope"), last.removeFromLeft (width / 2 - 2));
    place (idOf ("channel"), last.withTrimmedLeft (4));
}

void EqBandPanel::paint (juce::Graphics& g)
{
    ControlGroup::paint (g);
    const juce::Rectangle<int> badge (0, 1, 20, 20);
    g.setColour (EqGraph::colourOf (band));
    g.fillEllipse (badge.toFloat());
    g.setColour (colour::ink);
    drawText (g, juce::String (band + 1), TextStyle::strong, badge, juce::Justification::centred);
}

//==============================================================================
EqView::EqView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (graph);
    graph.onBandChosen = [this] { showPanel(); };
    graph.onWheel = [this] (auto& e, auto& details) { if (panel != nullptr) panel->wheel (e, details); };

    addChoice ("phase");
    addSlider ("gainScale", "Scale");
    addSlider ("mix", "Mix");
    addSlider ("output", "Output");

    const juce::String plusMinus = juce::CharPointer_UTF8 ("\xc2\xb1");
    addAndMakeVisible (rangeChoice);
    rangeChoice.setItems ({ { 6, plusMinus + "6 dB" }, { 12, plusMinus + "12 dB" }, { 18, plusMinus + "18 dB" }, { 30, plusMinus + "30 dB" } });
    rangeChoice.setSelected (graph.decibelRange());
    rangeChoice.onChange = [this] (int range) { graph.setDecibelRange (range); };

    addAndMakeVisible (compare);
    compare.onChange = [this] (int id) { graph.spectrum().compareWith (juce::jmax (0, id)); graph.repaint(); };
    updateComparable();
    showPanel();
}

/** Other tracks that have an equaliser: it is what sends their spectrum. */
void EqView::updateComparable()
{
    const auto& scene = device.workspace.scene;
    std::vector<int> found;
    std::vector<Dropdown::Item> items { { -1, "No comparison" } };

    for (auto& t : scene.trackList())
        for (auto& d : scene.devicesOn (t.number))
            if (d.type == "eq" && d.number != device.number)
            {
                items.push_back ({ d.number, t.name, t.colour, found.empty() });
                found.push_back (d.number);
                break;
            }

    if (found == comparable && compare.getSelected() != 0) return;
    comparable = found;
    if (std::find (found.begin(), found.end(), graph.spectrum().comparedDevice()) == found.end()) graph.spectrum().compareWith (0);
    compare.setItems (std::move (items));
    compare.setSelected (graph.spectrum().comparedDevice() != 0 ? graph.spectrum().comparedDevice() : -1);
}

void EqView::showPanel()
{
    panel.reset();

    if (graph.currentBand() >= 0)
    {
        panel = std::make_unique<EqBandPanel> (device, graph.currentBand());
        addAndMakeVisible (*panel);
        panel->setBounds (panelArea);
    }

    repaint (panelArea);
}

void EqView::refresh()
{
    DeviceView::refresh();
    updateComparable();
    graph.refresh();                    // may change the band that the panel is for
    if (panel != nullptr) panel->refresh();
}

void EqView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    panelArea = area.removeFromRight (EqBandPanel::width).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (margin);
    if (panel != nullptr) panel->setBounds (panelArea);

    auto below = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (6);
    graph.setBounds (area);

    rangeChoice.setBounds (below.removeFromLeft (80));
    below.removeFromLeft (size::gap);
    compare.setBounds (below.removeFromLeft (132));
    below.removeFromLeft (size::gap);
    place ("phase", below.removeFromLeft (108));
    below.removeFromLeft (size::gap);

    const int each = below.getWidth() / 3;
    for (auto* id : { "gainScale", "output", "mix" }) place (id, below.removeFromLeft (each).withTrimmedRight (size::gap).withSizeKeepingCentre (each - size::gap, ParameterSlider::height));
}

void EqView::paint (juce::Graphics& g)
{
    DeviceView::paint (g);
    if (panel != nullptr) return;
    g.setColour (colour::text3);
    drawText (g, "No band chosen", TextStyle::body, panelArea, juce::Justification::centred);
}
}
