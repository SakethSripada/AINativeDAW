#include "FilterView.h"
#include "dsp/devices/filter/FilterDevice.h"

namespace daw::ui
{
using dsp::filter::Model;

FilterCurve::FilterCurve (ShownDevice& d) : DeviceDisplay (d), spare (dsp::FilterDevice::create())
{
    spare->prepare ({ d.sampleRate(), 512 });
}

void FilterCurve::valuesChanged()
{
    for (int i = 0; i < device.numParameters(); ++i)
    {
        const auto& id = device.info (i).id;
        const bool movesCutoff = id == "envAmount" || id == "lfoAmount" || id == "keyTracking" || id == "bypass";
        spare->setParameter ((std::size_t) i, movesCutoff ? 0.0f : device.value (i));
    }

    spare->reset();
    response.measure (device.sampleRate(), [this] (float* left, float* right)
    {
        for (int at = 0; at < MeasuredResponse::length; at += 512)
        {
            dsp::Block block { left + at, right + at, 512 };
            spare->process (block);
        }
    });

    line = response.pathFor ((float) getWidth(), (float) getHeight() * 0.4f, (float) getHeight() / 60.0f);
}

void FilterCurve::refresh()
{
    DeviceDisplay::refresh();

    const bool isMoving = device.workspace.transport.isPlaying() && (value ("envAmount") != 0.0f || value ("lfoAmount") != 0.0f || value ("keyTracking") != 0.0f);
    const float now = isMoving ? device.meter (0) : 0.0f;
    if (now == cutoffNow) return;

    const FrequencyAxis axis { (float) getWidth() };
    for (float hz : { cutoffNow, now }) if (hz > 0.0f) repaint (juce::roundToInt (axis.xOf (hz)) - 2, 0, 4, getHeight());
    cutoffNow = now;
}

std::vector<DeviceDisplay::Handle> FilterCurve::handles() const
{
    const FrequencyAxis axis { (float) getWidth() };
    const float height = (float) getHeight() - 20.0f;
    return { { "Cutoff and resonance", { axis.xOf (juce::jlimit (20.0f, 20000.0f, value ("cutoff"))), 10.0f + height * (1.0f - value ("resonance") * 0.01f) },
               { "cutoff", [axis] (float x) { return axis.frequencyAt (x); } },
               { "resonance", [height] (float y) { return 100.0 * (1.0 - (y - 10.0f) / height); } } } };
}

void FilterCurve::draw (juce::Graphics& g)
{
    FrequencyAxis::drawGrid (g, getLocalBounds());
    g.setColour (colour::outline);
    g.fillRect (0.0f, std::floor ((float) getHeight() * 0.4f), (float) getWidth(), 1.0f);

    auto filled = line;
    filled.lineTo ((float) getWidth(), (float) getHeight() + 4.0f);
    filled.lineTo (0.0f, (float) getHeight() + 4.0f);
    filled.closeSubPath();
    g.setColour (device.colour().withAlpha (0.22f));
    g.fillPath (filled);
    g.setColour (colour::on);
    g.strokePath (line, juce::PathStrokeType (2.0f));

    if (cutoffNow <= 0.0f) return;
    g.setColour (device.colour());
    g.fillRect (FrequencyAxis { (float) getWidth() }.xOf (cutoffNow) - 0.5f, 0.0f, 1.0f, (float) getHeight());
}

//==============================================================================
FilterView::FilterView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (curve);
    addAndMakeVisible (sidechain);
    addChoice ("model");
    addChoice ("type");
    addChoice ("slope");
    addKnobs ({ { "cutoff", "Cutoff" }, { "resonance", "Reso" }, { "drive", "Drive" }, { "morph", "Morph" }, { "bass", "Bass" }, { "damping", "Damping" },
                { "keyTracking", "Key track" }, { "mix", "Mix" }, { "output", "Output" },
                { "envAmount", "Amount" }, { "envAttack", "Attack" }, { "envRelease", "Release" }, { "lfoAmount", "Amount" }, { "lfoRate", "Rate" } });
    addChoice ("polarity");
    addChoice ("envSource", "Follows");
    addChoice ("lfoShape");
    addChoice ("lfoDivision");
    addSwitch ("lfoSync", "Sync");
}

void FilterView::refresh()
{
    DeviceView::refresh();
    curve.refresh();
    sidechain.refresh();

    const auto model = (Model) device.choice ("model");
    const bool hasTypes = model == Model::stateVariable || model == Model::ladder;
    const bool isMorph = (hasTypes && (dsp::filter::Type) device.choice ("type") == dsp::filter::Type::morph) || model == Model::formant;
    for (auto* id : { "type", "slope" }) control (id).setVisible (hasTypes);
    control ("polarity").setVisible (model == Model::comb);
    setUsed ("morph", isMorph);
    setUsed ("bass", model == Model::ladder);
    setUsed ("damping", model == Model::comb);

    const bool hasEnvelope = device.value ("envAmount") != 0.0f, hasLfo = device.value ("lfoAmount") > 0.0f, isSynced = device.isOn ("lfoSync");
    for (auto* id : { "envAttack", "envRelease", "envSource" }) setUsed (id, hasEnvelope);
    for (auto* id : { "lfoShape", "lfoSync" }) setUsed (id, hasLfo);
    setUsed ("lfoRate", hasLfo && ! isSynced);
    setUsed ("lfoDivision", hasLfo && isSynced);
    sidechain.setVisible (device.choice ("envSource") == 1);
}

void FilterView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (230).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (16);

    auto choices = area.removeFromTop (size::controlHeight);
    place ("model", choices.removeFromLeft (120));
    choices.removeFromLeft (size::gap);
    place ("polarity", choices.withWidth (100));
    place ("type", choices.removeFromLeft (100));
    choices.removeFromLeft (size::gap);
    place ("slope", choices.removeFromLeft (100));
    area.removeFromTop (6);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "cutoff", "resonance", "drive", "morph", "bass", "damping", "keyTracking", "output", "mix" });
    area.removeFromBottom (8);
    curve.setBounds (area);

    addHeading ("Envelope", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "envAmount", "envAttack", "envRelease" });
    auto source = right.removeFromTop (size::controlHeight);
    place ("envSource", source);
    right.removeFromTop (size::gap);
    sidechain.setBounds (right.removeFromTop (size::controlHeight));
    right.removeFromTop (8);

    addHeading ("LFO", right.removeFromTop (headingHeight));
    auto lfo = right.removeFromTop (ParameterKnob::cellHeight);
    placeKnobs (lfo.removeFromLeft (124), { "lfoAmount", "lfoRate" });
    auto column = lfo.withTrimmedLeft (6);
    place ("lfoShape", column.removeFromTop (size::controlHeight));
    column.removeFromTop (size::gap);
    place ("lfoSync", column.removeFromLeft (44).withHeight (size::controlHeight));
    place ("lfoDivision", column.withTrimmedLeft (size::gap).withHeight (size::controlHeight));
}
}
