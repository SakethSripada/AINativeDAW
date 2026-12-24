#include "CharacterView.h"
#include "dsp/devices/character/CharacterDevice.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
dsp::GainCell::Settings cellOf (const ShownDevice& device)
{
    std::array<float, dsp::CharacterParameters::count> values;
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = device.value ((int) i);
    return dsp::CharacterDevice::cellSettings (values);
}

juce::String spanText (double seconds)
{
    if (seconds < 0.001) return juce::String (juce::roundToInt (seconds * 1.0e6)) + juce::String::fromUTF8 (" \xc2\xb5s");
    if (seconds < 1.0)   return (seconds < 0.01 ? juce::String (seconds * 1000.0, 1) : juce::String (juce::roundToInt (seconds * 1000.0))) + " ms";
    return juce::String (seconds, 1) + " s";
}

constexpr std::array<const char*, dsp::CharacterParameters::numModels> abouts
{
    "Gentle, lets go in two steps", "Fast, rough when it works hard", "Presses harder the louder it gets", "Clean, holds a mix together"
};
}

float CharacterCurve::outputFor (float input) const         { return input - (float) dsp::GainCell::reductionFor (input, cellOf (device)); }

void CharacterCurve::refresh()
{
    const bool isPlaying = device.workspace.transport.isPlaying();
    const float input = isPlaying ? juce::jlimit (quietest, 0.0f, device.meter (1)) : quietest, reduction = isPlaying ? device.meter (0) : 0.0f;

    if (std::abs (input - shownInput) > 0.1f || std::abs (reduction - shownReduction) > 0.1f)
    {
        const auto around = [this] { return juce::Rectangle<float> (14.0f, 14.0f).withCentre (dot()).getSmallestIntegerContainer(); };
        repaint (around());
        shownInput = input;
        shownReduction = reduction;
        repaint (around());
    }

    DeviceDisplay::refresh();
}

std::vector<DeviceDisplay::Handle> CharacterCurve::handles() const
{
    const float threshold = value ("threshold");
    return { { "Threshold", { xOf (threshold), yOf (outputFor (threshold)) }, { "threshold", [this] (float x) { return (double) ((1.0f - x / (float) getWidth()) * quietest); } }, {} } };
}

void CharacterCurve::draw (juce::Graphics& g)
{
    const PixelGrid grid (g);
    g.setColour (color::lineBar);
    for (float db = -50.0f; db < 0.0f; db += 10.0f)
    {
        g.fillRect (grid.down (xOf (db), 0.0f, (float) getHeight()));
        g.fillRect (grid.across (0.0f, yOf (db), (float) getWidth()));
    }

    g.setColour (color::outline);
    const float dashes[] { 3.0f, 3.0f };
    g.drawDashedLine ({ 0.0f, (float) getHeight(), (float) getWidth(), 0.0f }, dashes, 2);

    juce::Path line;
    for (int x = 0; x <= getWidth(); x += 3)
    {
        const float y = yOf (outputFor ((1.0f - (float) x / (float) getWidth()) * quietest));
        if (x == 0) line.startNewSubPath (0.0f, y);
        else        line.lineTo ((float) x, y);
    }
    drawCurve (g, line, device.color(), 0.0f, (float) getHeight());
    if (shownInput > quietest) drawHandle (g, dot(), color::on, 9.0f);

    const auto cell = cellOf (device);
    auto text = getLocalBounds().reduced (6, 4).removeFromBottom (28);
    g.setColour (color::text2);
    drawText (g, "Down in " + spanText (dsp::GainCell::attackSeconds (cell)), TextStyle::small, text.removeFromTop (14), juce::Justification::centredRight);
    drawText (g, "Back in " + spanText (dsp::GainCell::releaseSeconds (cell)) + (cell.isReleaseAutomatic || cell.model == dsp::CharacterParameters::optical ? ", then slowly" : ""), TextStyle::small, text, juce::Justification::centredRight);
}

//==============================================================================
CharacterView::CharacterView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    for (auto* c : std::initializer_list<juce::Component*> { &curve, &history, &sidechain }) addAndMakeVisible (c);
    addChoice ("model");
    addSwitch ("autoRelease", "Auto release");
    addSwitch ("autoMakeup", "Auto");
    addKnobs ({ { "threshold", "Threshold" }, { "ratio", "Ratio" }, { "attackTime", "Attack" }, { "releaseTime", "Release" }, { "color", "Color" }, { "makeup", "Makeup" },
                { "sidechainLowCut", "Low cut" }, { "stereoLink", "Link" }, { "mix", "Mix" }, { "output", "Output" } });
}

void CharacterView::refresh()
{
    DeviceView::refresh();
    curve.refresh();
    history.refresh();
    sidechain.refresh();
    const int model = device.choice ("model");
    setUsed ("autoRelease", model != dsp::CharacterParameters::optical);
    if (std::exchange (shownModel, model) != model) repaint (about);
}

void CharacterView::paint (juce::Graphics& g)
{
    DeviceView::paint (g);
    if (shownModel < 0) return;
    g.setColour (color::text2);
    drawText (g, abouts[(std::size_t) shownModel], TextStyle::small, about);
}

void CharacterView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (180).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    auto choices = area.removeFromTop (size::controlHeight);
    place ("model", choices.removeFromLeft (110));
    place ("autoRelease", choices.removeFromRight (90));
    about = choices.withTrimmedLeft (12).withTrimmedRight (8);
    area.removeFromTop (6);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "threshold", "ratio", "attackTime", "releaseTime", "color" });
    area.removeFromBottom (8);
    curve.setBounds (area.removeFromLeft (juce::jmin (area.getHeight() + 30, area.getWidth() / 2)));
    history.setBounds (area.withTrimmedLeft (8));

    addHeading ("Level", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "makeup", "mix", "output" });
    place ("autoMakeup", right.removeFromTop (size::controlHeight).withWidth (56));
    right.removeFromTop (8);
    addHeading ("Listens to", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight).withWidth (120), { "sidechainLowCut", "stereoLink" });
    sidechain.setBounds (right.removeFromBottom (size::controlHeight));
}
}
