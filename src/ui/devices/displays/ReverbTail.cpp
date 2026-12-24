#include "ReverbTail.h"
#include "dsp/control/TempoSync.h"
#include "dsp/devices/reverb/Shimmer.h"
#include "ui/devices/displays/ReverbSpace.h"

namespace daw::ui
{
namespace
{
const juce::Colour ofLows { 0xffffd9b0 }, ofHighs { 0xff8fb4ff };
}

void ReverbTail::refresh()
{
    if (const double now = device.workspace.scene.tempoAt (device.workspace.transport.position()); std::exchange (tempo, now) != now) renewShape();
    DeviceDisplay::refresh();
}

double ReverbTail::predelay() const
{
    return device.isOn ("predelaySync") ? dsp::noteLengthBeats (device.choice ("predelayNote")) * 60.0 / tempo : value ("predelay") * 0.001;
}

double ReverbTail::span() const
{
    const double wanted = ReverbSpace::secondsUntilSilent (device, tempo) * 1.05;
    double seconds = 0.5;
    while (seconds < wanted) seconds *= seconds < 3.0 ? 2.0 : 1.5;
    return seconds;
}

std::vector<DeviceDisplay::Handle> ReverbTail::handles() const
{
    if (device.isOn ("freeze")) return {};
    const double perPixel = span() / getWidth(), start = predelay(), decay = value ("decay");

    // Each line ends at 60 dB down. The points for lows and highs sit further up so that they don't meet.
    const auto point = [&] (const char* name, const char* id, double time, float down)
    {
        const bool isRatio = std::string_view (id) != "decay";
        const juce::Point<float> exact { (float) ((start + time * down) / perPixel), top + (bottom() - top) * down };
        return Handle { name, { juce::jlimit (9.0f, (float) getWidth() - 9.0f, exact.x), exact.y },
                        { id, [=] (float x) { return (x * perPixel - start) / down / (isRatio ? decay : 1.0); } }, {}, false, false, exact };
    };

    std::vector<Handle> result { point ("Decay", "decay", decay, 0.94f), point ("Low decay", "lowDecay", decay * value ("lowDecay"), 0.70f),
                                 point ("High decay", "highDecay", decay * value ("highDecay"), 0.45f) };
    if (! device.isOn ("predelaySync"))
    {
        const juce::Point<float> exact { (float) (start / perPixel), top };
        result.push_back ({ "Predelay", { juce::jmax (9.0f, exact.x), top }, { "predelay", [=] (float x) { return x * perPixel * 1000.0; } }, {}, false, false, exact });
    }
    return result;
}

void ReverbTail::drawShape (juce::Graphics& g)
{
    const double seconds = span(), start = predelay(), decay = value ("decay");
    const float low = bottom();
    const PixelGrid grid (g);

    const double step = seconds > 20.0 ? 10.0 : seconds > 8.0 ? 2.0 : seconds > 3.0 ? 1.0 : seconds > 1.0 ? 0.5 : 0.1;
    for (int i = 1; i * step < seconds * 0.98; ++i)
    {
        const double at = i * step;
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRect (grid.down (xOf (at), 0.0f, low));
        g.setColour (color::text3);
        if (xOf (at) < (float) getWidth() - 22.0f) drawText (g, (step < 1.0 ? juce::String (at, 1) : juce::String (juce::roundToInt (at))) + " s", TextStyle::small, { juce::roundToInt (xOf (at)) - 20, getHeight() - 16, 40, 14 }, juce::Justification::centred);
    }
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.fillRect (grid.across (0.0f, low, (float) getWidth()));

    if (device.isOn ("freeze"))
    {
        juce::Path held;
        held.startNewSubPath (xOf (start), top + 8.0f);
        held.lineTo ((float) getWidth(), top + 8.0f);
        drawLitCurve (g, held, device.color(), top, low);
        g.setColour (color::text2);
        return drawText (g, "Held until Freeze is off", TextStyle::small, getLocalBounds().withTrimmedBottom (18), juce::Justification::centred);
    }

    const auto fall = [&] (double time)
    {
        juce::Path p;
        p.startNewSubPath (xOf (start), top);
        p.lineTo (xOf (start + time), low);
        return p;
    };

    if (const double amount = value ("shimmer") * 0.01; amount > 0.0)
    {
        const float dashes[] { 4.0f, 3.0f };
        g.setColour (color::on.withAlpha (0.8f));
        g.drawDashedLine ({ xOf (start), top, xOf (start + decay * dsp::reverb::Shimmer::lengthening (amount)), low }, dashes, 2, 1.2f);
    }

    drawLitCurve (g, fall (decay * value ("lowDecay")), ofLows, top, low);
    drawLitCurve (g, fall (decay * value ("highDecay")), ofHighs, top, low);
    drawLitCurve (g, fall (decay), device.color().interpolatedWith (juce::Colours::white, 0.3f), top, low, false);

    // The first reflections come before the tail has built up.
    const float strength = value ("early") * 0.01f;
    fillRounded (g, { xOf (start), low - strength * (low - top), 3.0f, strength * (low - top) }, device.color(), size::radiusNote, topCorners);

    // Said at the right, where the lines have fallen, and in their order.
    int y = 8;
    const auto word = [&] (const juce::String& text, juce::Colour c)
    {
        const int width = juce::roundToInt (textWidth (text, TextStyle::small)) + 12;
        const juce::Rectangle<int> box { getWidth() - 8 - width, y, width, 16 };
        fillRounded (g, box.toFloat(), juce::Colour (0xff0c0d0f).withAlpha (0.72f), size::radiusItem);
        g.setColour (c);
        drawText (g, text, TextStyle::small, box, juce::Justification::centred);
        y += 19;
    };
    word ("Lows " + juce::String (decay * value ("lowDecay"), 1) + " s", ofLows);
    word ("Highs " + juce::String (decay * value ("highDecay"), 1) + " s", ofHighs);
    if (value ("shimmer") > 0.0f) word ("Shimmer", color::on);
}
}
