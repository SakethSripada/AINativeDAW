#include "DrumView.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
void DrumHit::copySettings (dsp::DrumDevice& copy) const
{
    for (int i = 0; i < device.numParameters(); ++i) copy.setParameter ((std::size_t) i, device.value (i));
}

void DrumHit::valuesChanged()
{
    constexpr double rate = 48000.0;
    constexpr int blockSize = 512, longest = 4 * 48000;
    constexpr float silence = 0.004f;                       // of the loudest moment, about -48 dB

    // At its set level and in the middle, without the differences between hits.
    copySettings (spare);
    spare.setParameter (dsp::drum::pan, 0.0f);
    spare.setParameter (dsp::drum::variation, 0.0f);
    spare.prepare ({ rate, blockSize });

    std::vector<float> left ((std::size_t) longest), right (left);
    const dsp::NoteEvent on { .velocity = 1.0f };
    float loudest = 0.0f;
    int lastHeard = 0;

    for (int start = 0; start < longest; start += blockSize)
    {
        dsp::Block block { .left = left.data() + start, .right = right.data() + start, .numSamples = juce::jmin (blockSize, longest - start) };
        if (start == 0) block.events = { &on, 1 };
        spare.process (block);

        const auto range = juce::FloatVectorOperations::findMinAndMax (block.left, block.numSamples);
        const float peak = juce::jmax (-range.getStart(), range.getEnd());
        loudest = juce::jmax (loudest, peak);
        if (peak > loudest * silence) lastHeard = start + block.numSamples;
        else if (start - lastHeard > (int) rate / 4) break;
    }

    end = lastHeard / rate;
    span = 0.25;
    while (span < end * 1.05 && span < 4.0) span *= 2.0;

    const auto frames = (std::size_t) (span * rate);
    waveform.update (dsp::SampleBuffer::create (std::span (left).first (frames), {}, rate), getWidth());
}

std::vector<DeviceDisplay::Handle> DrumHit::handles() const
{
    if (end <= 0.0) return {};
    const float at = (float) (end / span * getWidth());
    return { { "Length", { at, 0.0f }, { lengthId(), [at, length = value (lengthId())] (float x) { return (double) (length * x / at); } }, {}, true } };
}

void DrumHit::draw (juce::Graphics& g)
{
    const float height = (float) getHeight() - 14.0f;
    const PixelGrid grid (g);

    for (int i = 1; i < 5; ++i)
    {
        const double seconds = span * i / 5.0;
        const float x = grid.x ((float) (seconds / span * getWidth()));
        g.setColour (color::lineBar);
        g.fillRect (grid.down (x, 0.0f, height));
        if (std::abs (x - (float) (end / span * getWidth())) < 30.0f) continue;     // where the marker for the length would cross it
        g.setColour (color::text3);
        drawText (g, juce::String (juce::roundToInt (seconds * 1000.0)) + " ms", TextStyle::small, { (int) x - 30, getHeight() - 14, 60, 14 }, juce::Justification::centred);
    }

    g.setColour (color::line);
    g.fillRect (grid.across (0.0f, height * 0.5f, (float) getWidth()));
    g.setColour (device.color());
    waveform.draw (g, { 0.0f, 2.0f, (float) getWidth(), height - 4.0f }, 0, getWidth());
}

//==============================================================================
DrumView::DrumView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (hit);
    addChoice ("model");
    addChoice ("mode");
    addKnobs ({ { "length", "Length" }, { "snap", "Snap" }, { "body", "Body" }, { "noise", "Noise" }, { "brightness", "Bright" }, { "drive", "Drive" },
                { "transpose", "Transpose" }, { "tune", "Tune" }, { "velocity", "Velocity" }, { "variation", "Variation" },
                { "width", "Width" }, { "pan", "Pan" }, { "level", "Level" } });
}

void DrumView::refresh()
{
    DeviceView::refresh();
    hit.refresh();
}

void DrumView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto choices = area.removeFromTop (size::controlHeight);
    place ("model", choices.removeFromLeft (120));
    choices.removeFromLeft (10);
    place ("mode", choices.removeFromLeft (100));
    area.removeFromTop (6);

    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "transpose", "tune", "velocity", "variation", "width", "pan", "level" });
    area.removeFromBottom (4);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "length", "snap", "body", "noise", "brightness", "drive" });
    area.removeFromBottom (6);
    hit.setBounds (area);
}
}
