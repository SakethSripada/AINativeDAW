#include "MultibandView.h"
#include "ui/devices/eq/EqGraph.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
using namespace dsp::multiband;

std::string MultibandGraph::idOf (int band, std::string_view parameter)     { return "b" + std::to_string (band + 1) + "." + std::string (parameter); }
juce::Colour MultibandGraph::colorOf (int band)                             { return EqGraph::colorOf (band); }

juce::Range<float> MultibandGraph::columnOf (int band) const
{
    const float left = band == 0 ? 0.0f : axis().xOf (splits[(std::size_t) band - 1]);
    const float right = band == numBands() - 1 ? (float) getWidth() : axis().xOf (splits[(std::size_t) band]);
    return { juce::jlimit (0.0f, (float) getWidth(), left), juce::jlimit (left, (float) getWidth(), right) };
}

void MultibandGraph::valuesChanged()
{
    std::array<float, numParameters> values {};
    for (std::size_t i = 0; i < splits.size(); ++i) values[indexOf (Global::split1) + i] = value ("split" + std::to_string (i + 1));
    splits = splitsFrom (values, numBands());
}

void MultibandGraph::refresh()
{
    const bool isPlaying = device.workspace.transport.isPlaying();
    bool hasMoved = false;

    for (int b = 0; b < numBands(); ++b)
    {
        const auto i = (std::size_t) b;
        const float level = isPlaying ? juce::jmax (quietest, device.meter (levelMeterOf (b))) : quietest;
        const float change = isPlaying ? device.meter (gainMeterOf (b)) : 0.0f;
        hasMoved = hasMoved || std::abs (level - levels[i]) > 0.2f || std::abs (change - changes[i]) > 0.1f;
        levels[i] = level;
        changes[i] = change;
    }

    if (hasMoved) repaint();
    DeviceDisplay::refresh();
}

std::vector<DeviceDisplay::Handle> MultibandGraph::handles() const
{
    std::vector<Handle> result;
    const auto levelAt = [this] (float y) { return (double) (y / (float) getHeight() * quietest); };
    const auto frequencyAt = [this] (float x) { return axis().frequencyAt (x); };
    const int band = currentBand();
    const float middle = columnOf (band).getStart() + 0.5f * columnOf (band).getLength();

    result.push_back ({ "Threshold", { middle, yOf (value (idOf (band, "threshold"))) }, {}, { idOf (band, "threshold"), levelAt } });
    if (value (idOf (band, "lowRatio")) > 1.0f)
        result.push_back ({ "Low threshold", { middle, yOf (value (idOf (band, "lowThreshold"))) }, {}, { idOf (band, "lowThreshold"), levelAt } });

    for (int i = 0; i < numBands() - 1; ++i)
        result.push_back ({ "Split " + juce::String (i + 1), { axis().xOf (splits[(std::size_t) i]), 0.0f }, { "split" + std::to_string (i + 1), frequencyAt }, {}, true });

    return result;
}

void MultibandGraph::press (const juce::MouseEvent& e)
{
    for (int b = 0; b < numBands(); ++b)
        if (columnOf (b).contains (e.position.x)) current = b;

    repaint();
    if (onBandChosen) onBandChosen();
}

void MultibandGraph::draw (juce::Graphics& g)
{
    const float height = (float) getHeight();
    const PixelGrid grid (g);
    g.setColour (color::lineSection);
    const auto chosen = columnOf (currentBand());
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (chosen.getStart(), 0.0f, chosen.getEnd(), height));

    FrequencyAxis::drawGrid (g, getLocalBounds());
    g.setColour (color::line);
    for (float db = -20.0f; db > quietest; db -= 20.0f) g.fillRect (grid.across (0.0f, yOf (db), (float) getWidth()));

    for (int b = 0; b < numBands(); ++b)
    {
        const auto column = columnOf (b);
        const auto i = (std::size_t) b;
        const auto tint = colorOf (b);
        const bool isOff = device.isOn (idOf (b, "mute"));

        // The level that comes in, and as a brighter edge the one that goes out.
        const auto between = [&] (float from, float to) { return juce::Rectangle<float>::leftTopRightBottom (column.getStart() + 1.0f, yOf (from), column.getEnd() - 1.0f, yOf (to)); };
        g.setColour (tint.withAlpha (isOff ? 0.12f : 0.3f));
        g.fillRect (between (levels[i], quietest));

        if (levels[i] > quietest && ! isOff)
        {
            g.setColour (changes[i] < 0.0f ? color::reduction.withAlpha (0.55f) : tint.withAlpha (0.65f));
            g.fillRect (changes[i] < 0.0f ? between (levels[i], levels[i] + changes[i]) : between (levels[i] + changes[i], levels[i]));
        }

        const auto threshold = [&] (std::string_view id, std::string_view ratio)
        {
            g.setColour (tint.withAlpha (value (idOf (b, ratio)) > 1.0f && ! isOff ? 1.0f : 0.35f));
            g.fillRect (grid.across (column.getStart() + 3.0f, yOf (value (idOf (b, id))), column.getLength() - 6.0f));
        };
        threshold ("threshold", "ratio");
        if (value (idOf (b, "lowRatio")) > 1.0f) threshold ("lowThreshold", "lowRatio");

        const auto text = juce::Rectangle<float> (column.getStart(), 5.0f, column.getLength(), 14.0f).toNearestInt();
        if (text.getWidth() < 34) continue;
        g.setColour (isOff ? color::textOff : color::text);
        drawText (g, isOff ? juce::String ("Muted") : std::abs (changes[i]) < 0.05f ? juce::String ("0.0") : (changes[i] > 0.0f ? "+" : "") + decibelText (changes[i]),
                  TextStyle::small, text, juce::Justification::centred);
    }
}

//==============================================================================
MultibandPanel::MultibandPanel (ShownDevice& d, int b) : ControlGroup (d), band (b)
{
    addKnobs ({ { idOf ("threshold"), "Threshold" }, { idOf ("ratio"), "Ratio" }, { idOf ("knee"), "Knee" }, { idOf ("range"), "Range" },
                { idOf ("lowThreshold"), "Threshold" }, { idOf ("lowRatio"), "Ratio" }, { idOf ("gain"), "Gain" } });
    addChoice (idOf ("lowMode"));
    addSlider (idOf ("attack"), "Attack");
    addSlider (idOf ("release"), "Release");
    addSwitch (idOf ("sidechain"), "Sidechain");
    addSwitch (idOf ("solo"), "Solo");
    addSwitch (idOf ("mute"), "Mute");
    refresh();
}

void MultibandPanel::refresh()
{
    ControlGroup::refresh();
    const bool hasLow = device.value (idOf ("lowRatio")) > 1.0f;
    setUsed (idOf ("lowThreshold"), hasLow);
    setUsed (idOf ("lowMode"), hasLow);
}

void MultibandPanel::resized()
{
    clearHeadings();
    auto area = getLocalBounds();
    auto top = area.removeFromTop (size::controlHeight).withTrimmedLeft (26);
    place (idOf ("mute"), top.removeFromRight (46));
    top.removeFromRight (size::gap);
    place (idOf ("solo"), top.removeFromRight (44));
    top.removeFromRight (size::gap);
    place (idOf ("sidechain"), top.removeFromRight (76));

    area.removeFromTop (6);
    addHeading ("Loud sound", area.removeFromTop (headingHeight));
    placeKnobs (area.removeFromTop (ParameterKnob::cellHeight), { idOf ("threshold"), idOf ("ratio"), idOf ("knee"), idOf ("range") });
    area.removeFromTop (4);

    auto heading = area.removeFromTop (headingHeight);
    addHeading ("Quiet sound", heading);
    auto low = area.removeFromTop (ParameterKnob::cellHeight);
    placeKnobs (low, { idOf ("lowThreshold"), idOf ("lowRatio"), "", idOf ("gain") });
    place (idOf ("lowMode"), low.withTrimmedLeft (width / 2).withSize (width / 4 - 2, size::controlHeight).translated (0, 7));
    shareRow (area.removeFromBottom (ParameterSlider::height), { idOf ("attack"), idOf ("release") });
}

void MultibandPanel::paint (juce::Graphics& g)
{
    ControlGroup::paint (g);
    const juce::Rectangle<int> badge (0, 1, 20, 20);
    drawDot (g, badge.toFloat().getCentre(), 20.0f, knobColor());
    g.setColour (color::ink);
    drawText (g, juce::String (band + 1), TextStyle::strong, badge, juce::Justification::centred);
}

//==============================================================================
MultibandView::MultibandView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (graph);
    addAndMakeVisible (sidechain);
    graph.onBandChosen = [this] { showPanel(); };
    addKnobs ({ { "input", "Input" }, { "amount", "Amount" }, { "downward", "Downward" }, { "upward", "Upward" }, { "time", "Time" }, { "stereoLink", "Link" }, { "mix", "Mix" }, { "output", "Output" } });
    addChoice ("bands", "Bands");
    addChoice ("kind", "Type");
    showPanel();
}

void MultibandView::showPanel()
{
    if (std::exchange (shownBand, graph.currentBand()) == graph.currentBand()) return;
    panel = std::make_unique<MultibandPanel> (device, shownBand);
    addAndMakeVisible (*panel);
    panel->setBounds (panelArea);
}

void MultibandView::refresh()
{
    DeviceView::refresh();
    graph.refresh();
    sidechain.refresh();
    showPanel();                        // the chosen band may be gone
    panel->refresh();
}

void MultibandView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    panelArea = area.removeFromRight (MultibandPanel::width).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);
    panel->setBounds (panelArea);

    auto choices = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (8);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "input", "amount", "downward", "upward", "time", "stereoLink", "mix", "output" });
    area.removeFromBottom (8);
    graph.setBounds (area);

    place ("bands", choices.removeFromLeft (110));
    choices.removeFromLeft (size::gap);
    place ("kind", choices.removeFromLeft (160));
    sidechain.setBounds (choices.removeFromRight (240));
}
}
