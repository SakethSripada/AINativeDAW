#include "DelayView.h"
#include "dsp/control/TempoSync.h"
#include "dsp/devices/delay/DelayParameters.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
using dsp::delay::Mode;

void Echoes::refresh()
{
    // Synced echoes follow the song.
    if (const double now = device.workspace.scene.tempoAt (device.workspace.transport.position()); std::exchange (tempo, now) != now) repaint();
    DeviceDisplay::refresh();
}

double Echoes::secondsOf (bool isRight) const
{
    const double base = device.isOn ("sync") ? dsp::noteLengthBeats (device.choice (isRight ? "rightNote" : "leftNote")) * 60.0 / tempo
                                             : value (isRight ? "rightTime" : "leftTime") * 0.001;
    return base * (1.0 + value ("offset") * 0.01);
}

/** Room for a few echoes, in steps, so that the drawing doesn't stretch all the time. */
double Echoes::span() const
{
    const double wanted = 4.5 * juce::jmax (secondsOf (false), secondsOf (true));
    double seconds = 0.25;
    while (seconds < wanted) seconds *= 2.0;
    return seconds;
}

std::vector<DeviceDisplay::Handle> Echoes::handles() const
{
    std::vector<Handle> result;
    const float half = (float) getHeight() * 0.5f, height = half - 8.0f;
    const double perPixel = span() / getWidth();
    const auto x = [&] (double seconds) { return (float) (seconds / perPixel); };
    const auto time = [&] (const char* id)
    {
        return device.isOn ("sync") ? Axis {} : Axis { id, [perPixel, scale = 1000.0 / (1.0 + value ("offset") * 0.01)] (float at) { return at * perPixel * scale; } };
    };

    const auto mode = (Mode) device.choice ("mode");
    if (! device.isOn ("sync"))
    {
        result.push_back ({ mode == Mode::midSide ? "Middle time" : "Left time", { x (secondsOf (false)), half - height }, time ("leftTime"), {} });
        const double right = secondsOf (true) + (mode == Mode::pingPong ? secondsOf (false) : 0.0);
        auto axis = time ("rightTime");
        if (mode == Mode::pingPong) axis.valueAt = [valueAt = axis.valueAt, before = x (secondsOf (false))] (float at) { return valueAt (at - before); };
        const float level = mode == Mode::pingPong ? value ("feedback") * 0.01f : 1.0f;
        result.push_back ({ mode == Mode::midSide ? "Side time" : "Right time", { x (right), half + height * juce::jmin (1.0f, level) }, axis, {} });
    }

    // The second echo on the left shows what feedback leaves of the first.
    const double second = mode == Mode::pingPong ? 2.0 * secondsOf (false) + secondsOf (true) : 2.0 * secondsOf (false);
    const float power = mode == Mode::pingPong ? 2.0f : 1.0f;
    const float level = juce::jmin (1.0f, std::pow (value ("feedback") * 0.01f, power));
    result.push_back ({ "Feedback", { x (second), half - height * level }, {},
                        { "feedback", [half, height, power] (float y) { return 100.0 * std::pow (juce::jlimit (0.0, 1.0, (double) (half - y) / height), 1.0 / power); } } });
    return result;
}

void Echoes::draw (juce::Graphics& g)
{
    const float half = (float) getHeight() * 0.5f, height = half - 8.0f;
    const double seconds = span(), beat = 60.0 / tempo;

    const PixelGrid grid (g);

    g.setColour (colour::lineBar);
    for (double at = beat; at < seconds; at += beat * (seconds / beat > 32.0 ? 4.0 : 1.0))
        g.fillRect (grid.down ((float) (at / seconds * getWidth()), 0.0f, (float) getHeight()));

    g.setColour (colour::line);
    g.fillRect (grid.across (0.0f, half, (float) getWidth()));

    const auto mode = (Mode) device.choice ("mode");
    const double left = secondsOf (false), right = secondsOf (true);
    const float feedback = device.isOn ("freeze") ? 1.0f : value ("feedback") * 0.01f;
    const float blur = value ("diffusion") * 0.01f;

    const auto echo = [&] (double at, float level, bool isRight)
    {
        const float x = (float) (at / seconds * getWidth()), size = juce::jmin (1.0f, level) * height;
        // Diffusion spreads each echo over the time after it.
        const float width = 3.0f + blur * (float) ((isRight ? right : left) / seconds * getWidth()) * 0.8f;
        juce::Path shape;
        shape.addTriangle (x, half, x, isRight ? half + size : half - size, x + width, half);
        const auto tint = device.colour().withAlpha (0.3f + 0.6f * juce::jmin (1.0f, level));
        g.setColour (tint);
        if (blur > 0.0f) g.fillPath (shape);
        fillRounded (g, { x - 1.0f, isRight ? half : half - size, 3.0f, size }, tint, size::radiusNote, isRight ? bottomCorners : topCorners);
    };

    float level = 1.0f;
    if (mode == Mode::pingPong)
    {
        double at = left;
        for (int i = 0; i < 64 && at < seconds && level > 0.01f; ++i, level *= feedback)
        {
            echo (at, level, i % 2 == 1);
            at += i % 2 == 1 ? left : right;
        }
    }
    else
    {
        for (int i = 1; i < 256 && level > 0.01f && i * juce::jmin (left, right) < seconds; ++i, level *= feedback)
        {
            if (i * left < seconds) echo (i * left, level, false);
            if (i * right < seconds) echo (i * right, level, true);
        }
    }

    g.setColour (colour::text3);
    drawText (g, mode == Mode::midSide ? "Middle" : "Left", TextStyle::small, { 4, 3, 60, 14 });
    drawText (g, mode == Mode::midSide ? "Side" : "Right", TextStyle::small, { 4, getHeight() - 17, 60, 14 });
    drawText (g, timeText (seconds * 1000.0), TextStyle::small, { getWidth() - 64, getHeight() - 17, 60, 14 }, juce::Justification::centredRight);
}

//==============================================================================
DelayView::DelayView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (echoes);
    addChoice ("mode");
    addChoice ("leftNote", "Left");
    addChoice ("rightNote", "Right");
    addSwitch ("sync", "Sync");
    addSwitch ("freeze", "Freeze");
    addChoice ("changeMode");
    addKnobs ({ { "leftTime", "Left" }, { "rightTime", "Right" }, { "offset", "Offset" }, { "feedback", "Feedback" }, { "diffusion", "Diffusion" }, { "drive", "Drive" },
                { "lowCut", "Low cut" }, { "highCut", "High cut" }, { "resonance", "Reso" }, { "modulationRate", "Rate" }, { "modulationDepth", "Depth" }, { "glide", "Glide" },
                { "width", "Width" }, { "duck", "Duck" }, { "duckRelease", "Release" }, { "mix", "Mix" }, { "output", "Output" } });
}

void DelayView::refresh()
{
    DeviceView::refresh();
    echoes.refresh();

    const bool isSynced = device.isOn ("sync");
    for (auto* id : { "leftNote", "rightNote" }) control (id).setVisible (isSynced);
    for (auto* id : { "leftTime", "rightTime" }) setUsed (id, ! isSynced);
    setUsed ("glide", device.choice ("changeMode") == 0);
    setUsed ("modulationRate", device.value ("modulationDepth") > 0.0f);
    setUsed ("duckRelease", device.value ("duck") > 0.0f);
}

void DelayView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (290).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    auto choices = area.removeFromTop (size::controlHeight);
    place ("mode", choices.removeFromLeft (92));
    choices.removeFromLeft (size::gap);
    place ("sync", choices.removeFromLeft (46));
    place ("freeze", choices.removeFromRight (58));
    choices.removeFromLeft (10);
    choices.removeFromRight (10);
    place ("leftNote", choices.removeFromLeft (choices.getWidth() / 2).withTrimmedRight (5));
    place ("rightNote", choices.withTrimmedLeft (5));
    area.removeFromTop (6);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "leftTime", "rightTime", "offset", "feedback", "diffusion", "drive" });
    area.removeFromBottom (8);
    echoes.setBounds (area);

    const auto section = [&] (const char* heading, std::initializer_list<std::string_view> ids)
    {
        addHeading (heading, right.removeFromTop (headingHeight));
        auto row = right.removeFromTop (ParameterKnob::cellHeight);
        placeKnobs (row, ids);
        right.removeFromTop (6);
        return row;
    };

    section ("Tone of the echoes", { "lowCut", "highCut", "resonance", "width" });
    const auto movement = section ("Movement", { "modulationRate", "modulationDepth", "glide", "" });
    place ("changeMode", movement.withTrimmedLeft (movement.getWidth() * 3 / 4).withHeight (size::controlHeight).translated (0, 7));
    section ("Level", { "duck", "duckRelease", "mix", "output" });
}
}
