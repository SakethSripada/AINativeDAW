#include "ShifterView.h"
#include "dsp/devices/shifter/ShifterParameters.h"
#include "ui/devices/FrequencyAxis.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
using dsp::shifter::Mode;

namespace
{
constexpr double lowestPartial = 250.0;
constexpr int numPartials = 8, draggedPartial = 4;
}

std::vector<DeviceDisplay::Handle> ShiftedTones::handles() const
{
    const FrequencyAxis axis { (float) getWidth() };
    const double from = lowestPartial * draggedPartial;
    const float x = axis.xOf (juce::jlimit (20.0, 20000.0, from + value ("shift")));
    return { { "Shift", { x, (float) getHeight() * 0.5f }, { "shift", [axis, from] (float at) { return axis.frequencyAt (at) - from; } }, {} } };
}

void ShiftedTones::draw (juce::Graphics& g)
{
    const FrequencyAxis axis { (float) getWidth() };
    FrequencyAxis::drawGrid (g, getLocalBounds());
    const float half = (float) getHeight() * 0.5f, tallest = half - 20.0f;
    const auto mode = (Mode) device.choice ("mode");
    const double shift = value ("shift") + value ("fine");

    const auto bar = [&] (double hz, float level, bool isRight, float width, juce::Colour tint)
    {
        // Below zero a tone comes back up again.
        hz = std::abs (hz);
        if (hz < 20.0 || hz > 20000.0) return;
        const float height = tallest * level;
        fillRounded (g, { axis.xOf (hz) - 0.5f * width, isRight ? half : half - height, width, height }, tint, size::radiusNote, isRight ? bottomCorners : topCorners);
    };

    for (int i = 1; i <= numPartials; ++i)
    {
        const double hz = lowestPartial * i;
        const float level = 1.0f - 0.09f * (float) (i - 1);
        for (bool isRight : { false, true })
        {
            bar (hz, level, isRight, 1.0f, colour::outlineHover);
            if (mode != Mode::ring) bar (hz + (mode == Mode::opposite && isRight ? -shift : shift), level, isRight, 4.0f, device.colour());
            else for (double sign : { -1.0, 1.0 }) bar (hz + sign * shift, level * 0.7f, isRight, 4.0f, device.colour());
        }
    }

    g.setColour (colour::line);
    g.fillRect (PixelGrid (g).across (0.0f, half, (float) getWidth()));
    g.setColour (colour::text3);
    drawText (g, "Left", TextStyle::small, { 4, 3, 40, 14 });
    drawText (g, "Right", TextStyle::small, { 4, getHeight() - 31, 40, 14 });
}

//==============================================================================
ShifterView::ShifterView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (tones);
    for (auto* id : { "mode", "carrier", "division" }) addChoice (id);
    addSwitch ("followNotes", "Follow notes");
    addSwitch ("sync", "Sync");
    addKnobs ({ { "shift", "Shift" }, { "fine", "Fine" }, { "drive", "Drive" }, { "lfoRate", "Rate" }, { "lfoDepth", "Depth" }, { "feedback", "Feedback" }, { "delay", "Delay" },
                { "lowCut", "Low cut" }, { "highCut", "High cut" }, { "mix", "Mix" }, { "output", "Output" } });
}

void ShifterView::refresh()
{
    DeviceView::refresh();
    tones.refresh();

    const bool isRing = (Mode) device.choice ("mode") == Mode::ring, repeats = device.value ("feedback") > 0.0f, isSynced = device.isOn ("sync");
    control ("carrier").setVisible (isRing);
    control ("division").setVisible (isSynced);
    control ("delay").setVisible (! isSynced);
    for (auto* id : { "delay", "sync", "division" }) setUsed (id, repeats);
    setUsed ("lfoRate", device.value ("lfoDepth") > 0.0f);
}

void ShifterView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (240).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    auto choices = area.removeFromTop (size::controlHeight);
    place ("mode", choices.removeFromLeft (100));
    choices.removeFromLeft (size::gap);
    place ("carrier", choices.removeFromLeft (92));
    place ("followNotes", choices.removeFromRight (92));
    area.removeFromTop (6);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "shift", "fine", "lfoRate", "lfoDepth", "drive" });
    area.removeFromBottom (8);
    tones.setBounds (area);

    addHeading ("Shift again", right.removeFromTop (headingHeight));
    auto again = right.removeFromTop (ParameterKnob::cellHeight);
    placeKnobs (again.removeFromLeft (120), { "feedback", "delay" });
    auto column = again.withTrimmedLeft (6);
    place ("sync", column.removeFromTop (size::controlHeight).withWidth (46));
    column.removeFromTop (size::gap);
    place ("division", column.removeFromTop (size::controlHeight));
    right.removeFromTop (12);
    addHeading ("Tone and level", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "lowCut", "highCut", "mix", "output" });
}
}
