#include "TapeView.h"
#include "ui/devices/FrequencyAxis.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
double TapeTone::gainAt (double hz) const
{
    dsp::tape::Values values;
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = device.value ((int) i);

    const auto cut = [&] (dsp::tape::Parameter p, float off, bool isLow)
    {
        if (values[p] == off) return 0.0;
        const double ratio = isLow ? values[p] / hz : hz / values[p];
        return -10.0 * std::log10 (1.0 + std::pow (ratio, 4));
    };

    return dsp::tape::Magnetics::responseDb (values, hz) + cut (dsp::tape::lowCut, dsp::tape::lowCutOff, true) + cut (dsp::tape::highCut, dsp::tape::highCutOff, false);
}

std::vector<DeviceDisplay::Handle> TapeTone::handles() const
{
    const FrequencyAxis axis { (float) getWidth() };
    const float y = (float) getHeight() * 0.5f;
    const auto at = [axis] (float x) { return axis.frequencyAt (x); };
    return { { "Low cut", { juce::jmax (6.0f, axis.xOf (value ("lowCut"))), y }, { "lowCut", at }, {} },
             { "High cut", { juce::jmin ((float) getWidth() - 6.0f, axis.xOf (value ("highCut"))), y }, { "highCut", at }, {} } };
}

void TapeTone::draw (juce::Graphics& g)
{
    FrequencyAxis::drawGrid (g, getLocalBounds());
    const float middle = (float) getHeight() * 0.5f, perDb = middle / range;
    g.setColour (color::line);
    g.fillRect (PixelGrid (g).across (0.0f, middle, (float) getWidth()));

    const FrequencyAxis axis { (float) getWidth() };
    juce::Path line;
    for (float x = 0.0f; x <= (float) getWidth(); x += 2.0f)
    {
        const float y = middle - juce::jlimit (-range * 1.2f, range, (float) gainAt (axis.frequencyAt (x))) * perDb;
        if (x == 0.0f) line.startNewSubPath (x, y);
        else           line.lineTo (x, y);
    }
    drawCurve (g, line, device.color(), 0.0f, (float) getHeight());

    g.setColour (color::text2);
    drawText (g, "Tone", TextStyle::small, { 6, 4, 60, 14 });
}

//==============================================================================
void TapeMotion::connect (bool shouldListen)
{
    // Undo can replace a device, and the tap of the old one went with it.
    auto* tape = device.processor<dsp::TapeDevice>();
    auto* existing = tape != nullptr ? &tape->motionTap() : nullptr;
    if (tap == existing && tap != nullptr && ! shouldListen) tap->setActive (false);
    tap = shouldListen ? existing : nullptr;
    if (tap != nullptr && ! tap->isActive()) tap->setActive (true);
}

void TapeMotion::resized()
{
    DeviceDisplay::resized();
    columns.assign ((std::size_t) juce::jmax (1, getWidth() / 2), {});
    next = 0;
}

void TapeMotion::refresh()
{
    connect (true);

    if (tap != nullptr && ! columns.empty())
    {
        const int perColumn = juce::jmax (1, juce::roundToInt (device.sampleRate() * seconds / dsp::TapeDevice::motionStep / (double) columns.size()));
        std::array<dsp::AudioTap::Frame, 256> frames;
        bool hasNew = false;

        while (const auto count = tap->take (frames))
            for (std::size_t i = 0; i < count; ++i)
            {
                if (std::abs (frames[i].left) > std::abs (current.cents)) current.cents = frames[i].left;
                current.contact = juce::jmin (current.contact, frames[i].right);
                if (++numInColumn < perColumn) continue;
                columns[next] = std::exchange (current, {});
                next = (next + 1) % columns.size();
                numInColumn = 0;
                hasNew = true;
            }

        if (hasNew) repaint();
    }

    DeviceDisplay::refresh();
}

void TapeMotion::draw (juce::Graphics& g)
{
    const float width = (float) getWidth(), height = (float) getHeight(), middle = height * 0.5f;
    const PixelGrid grid (g);
    g.setColour (color::lineBar);
    for (float cents : { -20.0f, -10.0f, 10.0f, 20.0f }) g.fillRect (grid.across (0.0f, middle - cents / mostCents * middle, width));
    g.setColour (color::line);
    g.fillRect (grid.across (0.0f, middle, width));

    juce::RectangleList<float> gaps;
    juce::Path line;
    float widest = 0.0f;

    for (std::size_t i = 0; i < columns.size(); ++i)
    {
        const auto& c = columns[(next + i) % columns.size()];
        const float x = (float) i * 2.0f, y = middle - juce::jlimit (-1.0f, 1.0f, c.cents / mostCents) * (middle - 2.0f);
        if (c.contact < 0.98f) gaps.addWithoutMerging ({ x, height * c.contact, 2.0f, height * (1.0f - c.contact) });
        if (i == 0) line.startNewSubPath (x, y);
        else        line.lineTo (x, y);
        widest = juce::jmax (widest, std::abs (c.cents));
    }

    g.setColour (color::meterMid.withAlpha (0.45f));
    g.fillRectList (gaps);
    drawCurve (g, line, device.color(), 0.0f, height, false);

    const auto text = getLocalBounds().reduced (6, 4);
    g.setColour (color::text2);
    drawText (g, "Pitch", TextStyle::small, text.withHeight (14));
    drawText (g, juce::String (widest, 1) + " ct", TextStyle::small, text.withHeight (14), juce::Justification::centredRight);
    if (value ("dropouts") > 0.0f)
    {
        g.setColour (color::meterMid);
        drawText (g, "Dropouts", TextStyle::small, text.withTrimmedTop (text.getHeight() - 14));
    }
}

//==============================================================================
TapeView::TapeView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (tone);
    addAndMakeVisible (motion);
    addChoice ("medium");
    addChoice ("speed", "Speed");
    addSwitch ("noiseFades", "Stop with the sound");
    addKnobs ({ { "drive", "Drive" }, { "bias", "Bias" }, { "bump", "Low bump" }, { "lowCut", "Low cut" }, { "highCut", "High cut" }, { "wow", "Wow" }, { "flutter", "Flutter" }, { "dropouts", "Dropouts" },
                { "hiss", "Hiss" }, { "crackle", "Crackle" }, { "rumble", "Rumble" }, { "mix", "Mix" }, { "output", "Output" } });
}

void TapeView::refresh()
{
    DeviceView::refresh();
    tone.refresh();
    motion.refresh();
    setUsed ("speed", device.choice ("medium") != (int) dsp::tape::Medium::record);
    setUsed ("noiseFades", juce::jmax (device.value ("hiss"), device.value ("crackle"), device.value ("rumble")) > 0.0f);
}

void TapeView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (200).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    auto choices = area.removeFromTop (size::controlHeight);
    place ("medium", choices.removeFromLeft (100));
    choices.removeFromLeft (14);
    place ("speed", choices.removeFromLeft (130));
    area.removeFromTop (6);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "drive", "bias", "bump", "lowCut", "highCut", "mix", "output" });
    area.removeFromBottom (8);
    tone.setBounds (area.removeFromLeft (area.getWidth() / 2 - 4));
    motion.setBounds (area.withTrimmedLeft (8));

    addHeading ("Motor and wear", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "wow", "flutter", "dropouts" });
    right.removeFromTop (12);
    addHeading ("Noise", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "hiss", "crackle", "rumble" });
    right.removeFromTop (8);
    place ("noiseFades", right.removeFromTop (size::controlHeight).withWidth (136));
}
}
