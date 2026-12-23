#include "ReverbView.h"
#include "dsp/control/TempoSync.h"

namespace daw::ui
{
void ReverbTail::refresh()
{
    if (const double now = device.workspace.scene.tempo(); std::exchange (tempo, now) != now) repaint();
    DeviceDisplay::refresh();
}

double ReverbTail::predelay() const
{
    return device.isOn ("predelaySync") ? dsp::noteLengthBeats (device.choice ("predelayNote")) * 60.0 / tempo : value ("predelay") * 0.001;
}

double ReverbTail::span() const
{
    const double wanted = predelay() + value ("decay") * juce::jmax (1.0f, value ("lowDecay")) * 1.05;
    double seconds = 0.5;
    while (seconds < wanted) seconds *= seconds < 3.0 ? 2.0 : 1.5;
    return seconds;
}

std::vector<DeviceDisplay::Handle> ReverbTail::handles() const
{
    const double perPixel = span() / getWidth(), start = predelay(), decay = value ("decay");
    const float height = (float) getHeight() - 14.0f;

    // Each line ends at 60 dB down. The points for lows and highs sit further up so that they don't meet.
    const auto point = [&] (const char* name, const char* id, double time, float down)
    {
        const bool isRatio = std::string_view (id) != "decay";
        return Handle { name, { (float) ((start + time * down) / perPixel), 6.0f + (height - 6.0f) * down },
                        { id, [=] (float x) { return (x * perPixel - start) / down / (isRatio ? decay : 1.0); } }, {} };
    };

    std::vector<Handle> result { point ("Decay", "decay", decay, 1.0f), point ("Low decay", "lowDecay", decay * value ("lowDecay"), 0.75f),
                                 point ("High decay", "highDecay", decay * value ("highDecay"), 0.5f) };
    if (! device.isOn ("predelaySync"))
        result.push_back ({ "Predelay", { (float) (start / perPixel), 6.0f }, { "predelay", [=] (float x) { return x * perPixel * 1000.0; } }, {} });
    return result;
}

void ReverbTail::draw (juce::Graphics& g)
{
    const double seconds = span(), start = predelay(), decay = value ("decay");
    const float height = (float) getHeight() - 14.0f, top = 6.0f;
    const auto x = [&] (double at) { return (float) (at / seconds * getWidth()); };

    const double step = seconds > 20.0 ? 10.0 : seconds > 8.0 ? 2.0 : seconds > 3.0 ? 1.0 : seconds > 1.0 ? 0.5 : 0.1;
    for (double at = step; at < seconds; at += step)
    {
        g.setColour (colour::line);
        g.fillRect (std::floor (x (at)), 0.0f, 1.0f, height);
        g.setColour (colour::text3);
        drawText (g, juce::String (at, step < 1.0 ? 1 : 0) + " s", TextStyle::small, { juce::roundToInt (x (at)) - 20, getHeight() - 14, 40, 14 }, juce::Justification::centred);
    }

    const float strength = value ("early") * 0.01f;
    const bool isFrozen = device.isOn ("freeze");

    juce::Path body;
    body.startNewSubPath (x (start), height);
    body.lineTo (x (start), top);
    body.lineTo (x (isFrozen ? seconds : start + decay), isFrozen ? top : height);
    if (isFrozen) body.lineTo (x (seconds), height);
    body.closeSubPath();
    g.setColour (device.colour().withAlpha (0.25f));
    g.fillPath (body);

    g.setColour (colour::on);
    g.drawLine ({ x (start), top, x (isFrozen ? seconds : start + decay), isFrozen ? top : height }, 1.5f);

    if (! isFrozen)
    {
        g.setColour (colour::meterMid);
        g.drawLine ({ x (start), top, x (start + decay * value ("lowDecay")), height }, 1.0f);
        g.setColour (colour::solo);
        g.drawLine ({ x (start), top, x (start + decay * value ("highDecay")), height }, 1.0f);
    }

    // The first reflections come before the tail has built up.
    g.setColour (device.colour());
    g.fillRect (x (start) - 1.5f, height - strength * (height - top), 3.0f, strength * (height - top));

    g.setColour (colour::meterMid);
    drawText (g, "Lows", TextStyle::small, { getWidth() - 80, 4, 36, 14 }, juce::Justification::centredRight);
    g.setColour (colour::solo);
    drawText (g, "Highs", TextStyle::small, { getWidth() - 42, 4, 38, 14 }, juce::Justification::centredRight);
}

//==============================================================================
ReverbView::ReverbView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (tail);
    addChoice ("mode");
    addSwitch ("freeze", "Freeze");
    addSwitch ("predelaySync", "Sync");
    addChoice ("predelayNote", "Predelay");
    addKnobs ({ { "predelay", "Predelay" }, { "size", "Size" }, { "decay", "Decay" }, { "early", "Early" }, { "diffusion", "Diffusion" }, { "mix", "Mix" },
                { "lowDecay", "Lows" }, { "lowFreq", "Below" }, { "highDecay", "Highs" }, { "highFreq", "Above" },
                { "lowCut", "Low cut" }, { "highCut", "High cut" }, { "modulationRate", "Rate" }, { "modulationDepth", "Depth" },
                { "duck", "Duck" }, { "duckRelease", "Release" }, { "width", "Width" }, { "output", "Output" } });
}

void ReverbView::refresh()
{
    DeviceView::refresh();
    tail.refresh();

    const bool isSynced = device.isOn ("predelaySync");
    setUsed ("predelay", ! isSynced);
    control ("predelayNote").setVisible (isSynced);
    setUsed ("modulationRate", device.value ("modulationDepth") > 0.0f);
    setUsed ("duckRelease", device.value ("duck") > 0.0f);
    setUsed ("lowFreq", device.value ("lowDecay") != 1.0f);
    setUsed ("highFreq", device.value ("highDecay") != 1.0f);
}

void ReverbView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (260).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (16);

    auto choices = area.removeFromTop (size::controlHeight);
    place ("mode", choices.removeFromLeft (92));
    place ("freeze", choices.removeFromRight (58));
    choices.removeFromLeft (10);
    place ("predelaySync", choices.removeFromLeft (46));
    choices.removeFromLeft (10);
    place ("predelayNote", choices.removeFromLeft (140));
    area.removeFromTop (6);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "predelay", "size", "decay", "early", "diffusion", "mix" });
    area.removeFromBottom (8);
    tail.setBounds (area);

    const auto section = [&] (const char* heading, std::initializer_list<std::string_view> ids)
    {
        addHeading (heading, right.removeFromTop (headingHeight));
        placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), ids);
        right.removeFromTop (6);
    };

    section ("Decay of lows and highs", { "lowDecay", "lowFreq", "highDecay", "highFreq" });
    section ("Tone and movement", { "lowCut", "highCut", "modulationRate", "modulationDepth" });
    section ("Level", { "duck", "duckRelease", "width", "output" });
}
}
