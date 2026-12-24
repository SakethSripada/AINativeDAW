#include "GrainDelayView.h"
#include "dsp/core/Random.h"
#include "dsp/devices/graindelay/GrainDelayDevice.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr double span = 6.0;                // seconds across the drawing: the longest delay and scatter
constexpr double mostSemitones = 28.0;
constexpr int numDrawn = 18;
}

double GrainPicture::delay() const                      { return dsp::GrainDelayDevice::delayFor (isSynced(), value ("time"), device.choice ("delayNote"), tempo); }

// The first second gets the most room.
float GrainPicture::xOf (double seconds) const          { return (float) (std::sqrt (juce::jlimit (0.0, 1.0, seconds / span)) * getWidth()); }
double GrainPicture::secondsAt (float x) const          { const double share = juce::jlimit (0.0, 1.0, (double) x / getWidth()); return share * share * span; }
float GrainPicture::yOf (double semitones) const        { return (float) (0.5 - 0.5 * juce::jlimit (-1.0, 1.0, semitones / mostSemitones)) * (float) getHeight(); }

void GrainPicture::refresh()
{
    if (const double now = device.workspace.scene.tempoAt (device.workspace.transport.position()); std::exchange (tempo, now) != now) repaint();
    DeviceDisplay::refresh();
}

std::vector<DeviceDisplay::Handle> GrainPicture::handles() const
{
    const auto pitchAt = [this] (float y) { return juce::jlimit (-24.0, 24.0, (1.0 - 2.0 * (double) y / getHeight()) * mostSemitones); };
    const Axis pitch { "pitch", pitchAt };
    const juce::Point<float> at { xOf (delay()), yOf (value ("pitch")) };
    if (isSynced()) return { { "Pitch", at, {}, pitch } };
    return { { "Time and pitch", at, { "time", [this] (float x) { return juce::jlimit (5.0, 4000.0, secondsAt (x) * 1000.0); } }, pitch } };
}

void GrainPicture::draw (juce::Graphics& g)
{
    const PixelGrid grid (g);
    for (double seconds : { 0.1, 0.5, 1.0, 2.0, 4.0 })
    {
        g.setColour (color::lineBar);
        g.fillRect (grid.down (xOf (seconds), 0.0f, (float) getHeight()));
        g.setColour (color::text3);
        drawText (g, juce::String (seconds) + " s", TextStyle::small, juce::Rectangle<float> (xOf (seconds) + 3.0f, (float) getHeight() - 15.0f, 40.0f, 13.0f).toNearestInt());
    }
    g.setColour (color::line);
    g.fillRect (grid.across (0.0f, yOf (0.0), (float) getWidth()));

    // More for a denser stream, up to a number that can still be told apart.
    dsp::Random random (3);
    const int count = juce::jlimit (3, numDrawn, juce::roundToInt (value ("grainRate") * 0.7f));
    const double scatter = value ("scatter") * 0.001, size = value ("grainSize") * 0.001;
    const float edge = value ("shape") * 0.01f;

    for (int i = 0; i < count; ++i)
    {
        const double late = delay() + (double) random.unipolar() * scatter, pitch = value ("pitch") + (double) random.bipolar() * value ("pitchSpread");
        const bool isBackward = random.unipolar() < value ("backward") * 0.01f;
        const float side = random.bipolar() * value ("spread") * 0.01f;
        const float left = xOf (late), right = juce::jmax (left + 4.0f, xOf (late + size)), y = yOf (pitch);

        // Pointed at the end it begins softly from, and higher the more it is heard in the middle.
        const float half = 5.0f - 2.5f * std::abs (side), corner = juce::jmin (0.5f * (right - left), 12.0f) * (1.0f - edge);
        juce::Path grain;
        grain.startNewSubPath (left, y);
        grain.lineTo (left + corner, y - half);
        grain.lineTo (right - corner, y - half);
        grain.lineTo (right, y);
        grain.lineTo (right - corner, y + half);
        grain.lineTo (left + corner, y + half);
        grain.closeSubPath();
        g.setColour (device.color().withAlpha (isBackward ? 0.8f : 0.45f));
        if (isBackward) g.strokePath (grain, juce::PathStrokeType (1.0f));
        else            g.fillPath (grain);
    }

    if (! device.isOn ("freeze")) return;
    g.setColour (color::text);
    drawText (g, "Frozen", TextStyle::smallStrong, getLocalBounds().reduced (8, 5).removeFromTop (14), juce::Justification::centredRight);
}

//==============================================================================
GrainDelayView::GrainDelayView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (picture);
    addSwitch ("sync", "Sync");
    addChoice ("delayNote", "Note");
    addSlider ("time", "Time");
    addSwitch ("freeze", "Freeze");
    addKnobs ({ { "grainSize", "Size" }, { "grainRate", "Density" }, { "scatter", "Scatter" }, { "pitch", "Pitch" }, { "pitchSpread", "Pitch +/-" }, { "backward", "Reverse" }, { "spread", "Spread" },
                { "shape", "Shape" }, { "feedback", "Feedback" }, { "lowCut", "Low cut" }, { "highCut", "High cut" }, { "mix", "Mix" }, { "output", "Output" } });
}

void GrainDelayView::refresh()
{
    DeviceView::refresh();
    picture.refresh();
    setUsed ("delayNote", device.isOn ("sync"));
    setUsed ("time", ! device.isOn ("sync"));
}

void GrainDelayView::resized()
{
    auto area = getLocalBounds().reduced (margin).withHeight (DeviceView::height - 2 * margin);
    auto top = area.removeFromTop (size::controlHeight);
    place ("sync", top.removeFromLeft (52));
    top.removeFromLeft (size::gap);
    place ("delayNote", top.removeFromLeft (130));
    top.removeFromLeft (10);
    place ("freeze", top.removeFromRight (70));
    top.removeFromRight (10);
    place ("time", top.withSizeKeepingCentre (top.getWidth(), ParameterSlider::height));
    area.removeFromTop (6);

    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "feedback", "lowCut", "highCut", "", "shape", "mix", "output" });
    area.removeFromBottom (4);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "grainSize", "grainRate", "scatter", "pitch", "pitchSpread", "backward", "spread" });
    area.removeFromBottom (8);
    picture.setBounds (area);
}
}
