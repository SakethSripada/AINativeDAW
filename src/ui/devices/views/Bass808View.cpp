#include "Bass808View.h"

namespace daw::ui
{
float PitchFall::semitonesAt (double ms) const
{
    return value ("punch") * (float) std::exp (-ms / value ("punchTime")) + value ("drop") * (float) std::exp (-ms / value ("dropTime"));
}

std::vector<DeviceDisplay::Handle> PitchFall::handles() const
{
    const double punchTime = value ("punchTime"), dropTime = value ("dropTime");

    // Pixels stand for semitones as they did when the drag began, although the scale follows the values.
    const auto level = [this] (const char* id, float rest)
    {
        return Axis { id, [bottom = (float) getHeight() - 14.0f, scale = highest() / ((float) getHeight() - 24.0f), rest] (float y) { return (double) ((bottom - y) * scale - rest); } };
    };
    const auto time = [this] (const char* id) { return Axis { id, [this] (float x) { return timeAt (x); } }; };

    return { { "Punch", { 5.0f, yOf (value ("punch") + value ("drop")) }, {}, level ("punch", value ("drop")) },
             { "Punch time", { xOf (punchTime), yOf (semitonesAt (punchTime)) }, time ("punchTime"), {} },
             { "Drop", { xOf (dropTime), yOf (value ("drop") * std::exp (-1.0f)) }, time ("dropTime"),
               { "drop", [bottom = (float) getHeight() - 14.0f, scale = highest() / ((float) getHeight() - 24.0f)] (float y) { return (double) ((bottom - y) * scale) * std::exp (1.0); } } } };
}

void PitchFall::draw (juce::Graphics& g)
{
    for (int ms : { 10, 50, 100, 200, 500 })
    {
        const int x = juce::roundToInt (xOf (ms));
        g.setColour (colour::line);
        g.fillRect (x, 0, 1, getHeight() - 14);
        g.setColour (colour::text3);
        drawText (g, juce::String (ms), TextStyle::small, { x - 16, getHeight() - 14, 32, 14 }, juce::Justification::centred);
    }

    for (int semitones = 12; (float) semitones < highest(); semitones += 12)
    {
        g.setColour (colour::line);
        g.fillRect (0.0f, std::floor (yOf ((float) semitones)), (float) getWidth(), 1.0f);
    }

    g.setColour (colour::outline);
    g.fillRect (0.0f, std::floor (yOf (0.0f)), (float) getWidth(), 1.0f);

    juce::Path line;
    line.startNewSubPath (0.0f, yOf (semitonesAt (0.0)));
    for (int x = 2; x <= getWidth(); x += 2) line.lineTo ((float) x, yOf (semitonesAt (timeAt ((float) x))));

    auto filled = line;
    filled.lineTo ((float) getWidth(), yOf (0.0f));
    filled.lineTo (0.0f, yOf (0.0f));
    filled.closeSubPath();
    g.setColour (device.colour().withAlpha (0.22f));
    g.fillPath (filled);
    g.setColour (colour::on);
    g.strokePath (line, juce::PathStrokeType (1.5f));
}

//==============================================================================
Bass808View::Bass808View (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (pitch);
    addAndMakeVisible (level);
    addKnobs ({ { "punch", "Punch" }, { "punchTime", "Time" }, { "drop", "Drop" }, { "dropTime", "Time" },
                { "attack", "Attack" }, { "hold", "Hold" }, { "decay", "Decay" }, { "release", "Release" },
                { "shape", "Shape" }, { "harmonics", "Harmonics" }, { "drive", "Drive" }, { "tone", "Tone" },
                { "click", "Click" }, { "clickTone", "Tone" }, { "clickTime", "Time" }, { "phase", "Phase" },
                { "transpose", "Transpose" }, { "tune", "Tune" }, { "glideTime", "Glide" }, { "glideCurve", "Curve" },
                { "velocity", "Velocity" }, { "keepLevel", "Even" }, { "level", "Level" } });
    addChoice ("mode");
    addChoice ("glideMode", "Glide");
    addChoice ("driveCurve", "Drive");
    addChoice ("retrigger", "Phase");
}

void Bass808View::refresh()
{
    DeviceView::refresh();
    pitch.refresh();
    level.refresh();
    setUsed ("punchTime", device.value ("punch") > 0.0f);
    setUsed ("dropTime", device.value ("drop") > 0.0f);
    for (auto* id : { "clickTone", "clickTime" }) setUsed (id, device.value ("click") > 0.0f);
    for (auto* id : { "glideTime", "glideCurve" }) setUsed (id, device.choice ("glideMode") != 0);
}

void Bass808View::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (324).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (16);

    auto choices = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (8);
    auto knobs = area.removeFromBottom (ParameterKnob::cellHeight);
    area.removeFromBottom (6);
    auto headings = area.removeFromTop (headingHeight);

    const int half = area.getWidth() / 2;
    addHeading ("Pitch", headings.withWidth (half));
    addHeading ("Level", headings.withTrimmedLeft (half + 4));
    pitch.setBounds (area.removeFromLeft (half - 4));
    level.setBounds (area.withTrimmedLeft (8));
    placeKnobs (knobs.removeFromLeft (half - 4), { "punch", "punchTime", "drop", "dropTime" });
    placeKnobs (knobs.withTrimmedLeft (8), { "attack", "hold", "decay", "release" });

    place ("mode", choices.removeFromLeft (92));
    for (auto* id : { "glideMode", "driveCurve", "retrigger" }) place (id, choices.removeFromLeft ((choices.getWidth()) / (id == std::string_view ("glideMode") ? 3 : id == std::string_view ("driveCurve") ? 2 : 1)).withTrimmedLeft (10));

    const auto section = [&] (const char* heading, std::initializer_list<std::string_view> ids, int width)
    {
        auto part = right.removeFromTop (headingHeight + ParameterKnob::cellHeight).withWidth (width);
        addHeading (heading, part.removeFromTop (headingHeight));
        placeKnobs (part, ids);
        right.removeFromTop (6);
    };

    const auto whole = right;
    section ("Sound", { "shape", "harmonics", "drive", "tone" }, 216);
    section ("Click", { "click", "clickTone", "clickTime", "phase" }, 216);
    section ("Notes", { "transpose", "tune", "glideTime", "glideCurve", "velocity", "keepLevel" }, 324);
    placeKnobs (whole.withTrimmedLeft (270).withTrimmedTop (headingHeight).withHeight (ParameterKnob::cellHeight), { "level" });
}
}
