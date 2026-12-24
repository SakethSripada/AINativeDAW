#include "AmpRig.h"
#include "dsp/devices/amp/AmpCore.h"
#include "ui/devices/FrequencyAxis.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
int AmpTubes::count() const
{
    switch ((dsp::amp::Model) device.choice ("model"))
    {
        case dsp::amp::Model::clean: case dsp::amp::Model::breakup:    return 2;
        case dsp::amp::Model::crunch: case dsp::amp::Model::bass:      return 3;
        case dsp::amp::Model::highGain: case dsp::amp::Model::numModels:   break;
    }
    return 4;
}

juce::Rectangle<float> AmpTubes::tube (int index) const
{
    const auto area = getLocalBounds().toFloat().reduced (16.0f, 0.0f).withTrimmedTop (16.0f).withTrimmedBottom (15.0f);
    const float each = area.getWidth() / (float) count(), width = juce::jmin (each * 0.72f, area.getHeight() * 0.42f);
    return juce::Rectangle<float> (width, area.getHeight()).withCentre ({ area.getX() + each * ((float) index + 0.5f), area.getCentreY() });
}

/** A heater is slow: it takes a moment to get hot, and longer to cool. */
void AmpTubes::refresh()
{
    const bool isPlaying = device.workspace.transport.isPlaying();
    const float loudness = isPlaying ? juce::jlimit (0.0f, 1.0f, 1.0f + (device.meter (0) + 4.0f) / 40.0f) : 0.0f;
    const float wanted = isPlaying ? juce::jlimit (0.0f, 1.0f, 0.22f + loudness * (0.35f + 0.0055f * value ("gain") + 0.002f * value ("master"))) : 0.0f;
    const float next = glow + (wanted - glow) * (wanted > glow ? 0.35f : 0.07f);
    const float shown = std::abs (next - wanted) < 0.004f ? wanted : next;
    if (std::exchange (glow, shown) != shown) repaint();
    DeviceDisplay::refresh();
}

void AmpTubes::drawShape (juce::Graphics& g)
{
    for (int i = 0; i < count(); ++i)
    {
        const auto t = tube (i);
        const float w = t.getWidth(), base = t.getHeight() * 0.13f;
        const auto glass = t.withTrimmedBottom (base);
        juce::Path bulb;
        bulb.addRoundedRectangle (glass.getX(), glass.getY(), w, glass.getHeight(), w * 0.42f, w * 0.42f, true, true, false, false);
        g.setGradientFill (juce::ColourGradient::horizontal (juce::Colours::white.withAlpha (0.10f), t.getX(), juce::Colours::white.withAlpha (0.02f), t.getRight()));
        g.fillPath (bulb);

        // The plates inside, on their two rods, with a silver cap of getter above them.
        const auto plates = glass.withSizeKeepingCentre (w * 0.56f, glass.getHeight() * 0.52f).translated (0.0f, glass.getHeight() * 0.10f);
        g.setGradientFill (juce::ColourGradient::horizontal (juce::Colour (0xff55585b), plates.getX(), juce::Colour (0xff232527), plates.getRight()));
        g.fillRoundedRectangle (plates, 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        for (float x : { 0.3f, 0.7f }) g.fillRect (juce::Rectangle<float> (plates.getX() + plates.getWidth() * x, plates.getY() + 3.0f, 1.2f, plates.getHeight() - 6.0f));
        g.setColour (juce::Colour (0xff8f9396).withAlpha (0.6f));
        for (float x : { 0.12f, 0.88f }) g.fillRect (juce::Rectangle<float> (plates.getX() + plates.getWidth() * x - 0.6f, plates.getY() - glass.getHeight() * 0.13f, 1.2f, glass.getBottom() - plates.getY() + glass.getHeight() * 0.13f));
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white.withAlpha (0.36f), glass.getY(), juce::Colours::white.withAlpha (0.0f), glass.getY() + glass.getHeight() * 0.17f));
        g.fillPath (bulb);

        g.setColour (juce::Colours::white.withAlpha (0.20f));
        g.strokePath (bulb, juce::PathStrokeType (1.0f));
        g.setColour (juce::Colours::white.withAlpha (0.22f));
        g.fillRoundedRectangle (glass.getX() + w * 0.13f, glass.getY() + w * 0.35f, 2.0f, glass.getHeight() * 0.52f, 1.0f);
        g.setGradientFill (juce::ColourGradient::horizontal (juce::Colour (0xff5a5550), t.getX(), juce::Colour (0xff242220), t.getRight()));
        g.fillRect (t.withTop (glass.getBottom()).expanded (w * 0.04f, 0.0f));
    }
}

void AmpTubes::draw (juce::Graphics& g)
{
    if (glow <= 0.0f) return;
    for (int i = 0; i < count(); ++i)
    {
        const auto t = tube (i);
        const juce::Point<float> center { t.getCentreX(), t.getCentreY() + t.getHeight() * 0.04f };
        const auto light = t.withSizeKeepingCentre (t.getWidth() * 1.9f, t.getHeight() * 0.95f).withCentre (center);
        const juce::Colour hot (0xffff9436);
        juce::ColourGradient halo (hot.withAlpha (0.62f * glow), center, hot.withAlpha (0.0f), center.translated (t.getWidth() * 0.95f, 0.0f), true);
        halo.addColour (0.35, hot.withAlpha (0.32f * glow));
        g.setGradientFill (halo);
        g.fillEllipse (light);
        g.setColour (juce::Colour (0xffffd9a0).withAlpha (juce::jmin (1.0f, 0.25f + glow)));
        const auto heater = juce::Rectangle<float> (2.2f, t.getHeight() * 0.30f).withCentre (center.translated (0.0f, t.getHeight() * 0.02f));
        g.fillRoundedRectangle (heater, 1.1f);
    }
}

//==============================================================================
void AmpTone::drawGround (juce::Graphics& g)
{
    FrequencyAxis::drawGrid (g, getLocalBounds());
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.fillRect (PixelGrid (g).across (0.0f, yOf (0.0), (float) getWidth()));
}

void AmpTone::drawShape (juce::Graphics& g)
{
    const FrequencyAxis axis { (float) getWidth() };
    dsp::amp::Values values;
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = device.value ((int) i);
    const dsp::CabinetBody body { (int) values[dsp::amp::cabinet], values[dsp::amp::position] * 0.01, values[dsp::amp::distance] * 0.01 };
    const bool hasCabinet = body.cabinet > 0 && ! hasFile;

    juce::Path alone, together;
    for (float x = 0.0f; x <= (float) getWidth(); x += 2.0f)
    {
        const double hz = axis.frequencyAt (x), amp = dsp::amp::AmpCore::toneDb (values, hz), all = hasCabinet ? amp + dsp::CabinetBody::gainDb (body, hz) : amp;
        if (x == 0.0f) { alone.startNewSubPath (x, yOf (amp)); together.startNewSubPath (x, yOf (all)); }
        else           { alone.lineTo (x, yOf (amp)); together.lineTo (x, yOf (all)); }
    }

    if (hasCabinet)
    {
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.strokePath (alone, juce::PathStrokeType (1.0f));
    }
    drawLitCurve (g, together, device.color(), 0.0f, (float) getHeight());

    g.setColour (color::text2);
    drawText (g, hasCabinet ? "Tone at the microphone" : "Tone of the amplifier", TextStyle::small, { 10, 5, getWidth() - 20, 14 });
}
}
