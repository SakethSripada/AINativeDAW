#include "GrainStream.h"
#include "dsp/core/Random.h"
#include "dsp/devices/graindelay/GrainDelayDevice.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
GrainStream::GrainStream (ShownDevice& d)
    : DeviceDisplay (d), started ([&d] { auto* processor = d.processor<dsp::GrainDelayDevice>(); return processor != nullptr ? &processor->grainTap() : nullptr; })
{
    keepLayers (0.13f);
}

double GrainStream::delay() const                       { return dsp::GrainDelayDevice::delayFor (isSynced(), value ("time"), device.choice ("delayNote"), tempo); }

float GrainStream::xOf (double seconds) const           { return (float) (seconds / span * getWidth()); }
double GrainStream::secondsAt (float x) const           { return (double) x / getWidth() * span; }
float GrainStream::yOf (double semitones) const         { return (float) (0.5 - 0.5 * semitones / mostSemitones) * bottom(); }

juce::Rectangle<float> GrainStream::zone() const
{
    const double pitch = value ("pitch"), stray = value ("pitchSpread"), size = value ("grainSize") * 0.001, first = delay(), edge = halfHeight (0.0f) + 3.0f;
    const double newest = juce::jmax (first, headStart (pitch - stray)), oldest = juce::jmax (first + value ("scatter") * 0.001, headStart (pitch + stray)) + size;
    return juce::Rectangle<float>::leftTopRightBottom (xOf (newest), yOf (pitch + stray) - (float) edge, juce::jmax (xOf (newest) + 4.0f, xOf (oldest)), yOf (pitch - stray) + (float) edge);
}

bool GrainStream::readGrains()
{
    const auto before = grains.size();
    std::erase_if (grains, [this] (const Grain& g) { return now - g.born > (double) g.seconds + afterglow; });
    bool hasNew = false;

    const auto frames = started.take();
    for (std::size_t i = 0; i + 2 < frames.size(); i += dsp::GrainDelayDevice::framesPerGrain)
    {
        const float strength = juce::jlimit (0.0f, 1.0f, 1.0f + (frames[i + 2].right + 6.0f) / 54.0f);
        if (strength <= 0.0f && ! device.isOn ("freeze")) continue;
        grains.push_back ({ now, frames[i].left, frames[i].right, frames[i + 1].left, frames[i + 1].right, device.isOn ("freeze") ? 0.8f : strength, frames[i + 2].left > 0.5f });
        hasNew = true;
    }

    return hasNew || before > 0;
}

/** The recording goes on while the song plays, and stops where it is frozen. */
bool GrainStream::record (double step)
{
    if (! device.workspace.transport.isPlaying() || device.isOn ("freeze")) return false;
    clock += step;
    heard.add (clock, juce::jlimit (0.0f, 1.0f, 1.0f + (device.meter (0) + 3.0f) / 42.0f));
    return true;
}

/** Wide and high enough for all grains that can come, and not much more. */
bool GrainStream::fitRuler()
{
    const double highestPitch = value ("pitch") + value ("pitchSpread"), farthest = std::abs (value ("pitch")) + value ("pitchSpread");
    const double latest = 1.15 * (juce::jmax (delay() + value ("scatter") * 0.001, headStart (highestPitch)) + value ("grainSize") * 0.001);
    double wide = 0.25;
    for (int step = 0; wide < latest; ++step) wide *= step % 2 == 0 ? 1.5 : 4.0 / 3.0;          // 0.25, 0.375, 0.5, 0.75, 1 ...
    const double high = farthest <= 13.0 ? 16.0 : farthest <= 25.0 ? 28.0 : 54.0;
    const bool isNew = std::exchange (span, wide) != wide;
    return std::exchange (mostSemitones, high) != high || isNew;
}

float GrainStream::halfHeight (float side) const        { return juce::jlimit (5.0f, 13.0f, (float) getHeight() * 0.05f) * (1.0f - 0.4f * std::abs (side)); }

void GrainStream::refresh()
{
    if (const double beats = device.workspace.scene.tempoAt (device.workspace.transport.position()); std::exchange (tempo, beats) != beats && isSynced()) renewShape();

    // The ruler stays while a point is dragged, so that it stays under the pointer.
    if (! device.isChanging() && fitRuler()) resized();
    now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const double step = juce::jlimit (0.0, 0.1, now - std::exchange (lastTime, now));
    const bool hasMoved = record (step), hasGrains = readGrains();
    if (hasMoved || hasGrains) repaint();
    DeviceDisplay::refresh();
}

std::vector<DeviceDisplay::Handle> GrainStream::handles() const
{
    const double start = delay(), pitch = value ("pitch");
    const auto pitchAt = [this] (float y) { return juce::jlimit (-24.0, 24.0, semitonesAt (y)); };
    const juce::Point<float> exact { xOf (start), yOf (pitch) }, at { juce::jlimit (9.0f, (float) getWidth() - 9.0f, exact.x), exact.y };

    // The other stands on the corner of the zone, away from where its values are.
    const auto corner = zone().getBottomRight();
    const juce::Point<float> strayed { xOf (start + value ("scatter") * 0.001), yOf (pitch - value ("pitchSpread")) };
    std::vector<Handle> result { { "Scatter and spread of pitch", { juce::jmin ((float) getWidth() - 9.0f, corner.x), juce::jmin (bottom() - 9.0f, corner.y) },
                                   { "scatter", [this, start] (float x) { return juce::jlimit (0.0, 2000.0, (secondsAt (x) - start) * 1000.0); } },
                                   { "pitchSpread", [this, pitch] (float y) { return juce::jlimit (0.0, 24.0, pitch - semitonesAt (y)); } }, false, false, strayed } };
    if (isSynced()) result.push_back ({ "Pitch", at, {}, { "pitch", pitchAt }, false, false, exact });
    else            result.push_back ({ "Time and pitch", at, { "time", [this] (float x) { return juce::jlimit (5.0, 4000.0, secondsAt (x) * 1000.0); } }, { "pitch", pitchAt }, false, false, exact });
    return result;
}

void GrainStream::drawGround (juce::Graphics& g)
{
    const PixelGrid grid (g);
    for (double seconds : { span * 0.25, span * 0.5, span * 0.75 })
    {
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRect (grid.down (xOf (seconds), 0.0f, bottom()));
        if (! hasLabels) continue;
        g.setColour (color::text3);
        drawText (g, seconds < 1.0 ? juce::String (juce::roundToInt (seconds * 1000.0)) + " ms" : juce::String (seconds, 1) + " s", TextStyle::small, { juce::roundToInt (xOf (seconds)) - 30, getHeight() - 15, 60, 14 }, juce::Justification::centred);
    }

    if (hasLabels)
    {
        g.setColour (color::text3);
        drawText (g, "Now", TextStyle::small, { 8, getHeight() - 15, 40, 14 });
        drawText (g, "Ago", TextStyle::small, { getWidth() - 48, getHeight() - 15, 40, 14 }, juce::Justification::centredRight);
    }

    for (int semitones : { -48, -24, -12, 0, 12, 24, 48 })
    {
        if (std::abs (semitones) > mostSemitones) continue;
        g.setColour (juce::Colours::white.withAlpha (semitones == 0 ? 0.12f : 0.045f));
        g.fillRect (grid.across (0.0f, yOf (semitones), (float) getWidth()));
        if (! hasLabels) continue;
        g.setColour (color::text3);
        drawText (g, (semitones > 0 ? "+" : "") + juce::String (semitones), TextStyle::small, { getWidth() - 40, juce::roundToInt (yOf (semitones)) - (semitones == 24 ? 0 : 15), 32, 14 }, juce::Justification::centredRight);
    }
}

void GrainStream::drawShape (juce::Graphics& g)
{
    // Where grains can fall.
    const auto area = zone();
    g.setColour (device.color().withAlpha (0.07f));
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour (device.color().withAlpha (0.30f));
    g.drawRoundedRectangle (area, 6.0f, 1.0f);
}

/** Pointed at the ends as far as it begins and ends softly; an outline alone plays backward. */
void GrainStream::drawGrain (juce::Graphics& g, juce::Rectangle<float> r, bool isReversed, float strength, bool isLit) const
{
    const float corner = juce::jmin (0.5f * r.getWidth(), 14.0f) * (1.0f - 0.9f * value ("shape") * 0.01f), y = r.getCentreY();
    juce::Path grain;
    grain.startNewSubPath (r.getX(), y);
    grain.lineTo (r.getX() + corner, r.getY());
    grain.lineTo (r.getRight() - corner, r.getY());
    grain.lineTo (r.getRight(), y);
    grain.lineTo (r.getRight() - corner, r.getBottom());
    grain.lineTo (r.getX() + corner, r.getBottom());
    grain.closeSubPath();

    const auto tone = isLit ? device.color().interpolatedWith (juce::Colours::white, 0.45f * strength) : device.color();
    g.setColour (tone.withAlpha (strength * (isReversed ? 0.25f : 0.90f)));
    g.fillPath (grain);
    g.setColour (isReversed ? tone.withAlpha (strength) : juce::Colours::black.withAlpha (0.45f * strength));
    g.strokePath (grain, juce::PathStrokeType (isReversed ? 1.5f : 1.0f));
}

/** What one moment of the sound would leave behind, while nothing is played. */
void GrainStream::drawExample (juce::Graphics& g) const
{
    dsp::Random random (3);
    const int count = juce::jlimit (3, 18, juce::roundToInt (value ("grainRate") * 0.7f));
    for (int i = 0; i < count; ++i)
    {
        const double pitch = value ("pitch") + (double) random.bipolar() * value ("pitchSpread");
        const double back = juce::jmax (headStart (pitch), delay() + (double) random.unipolar() * value ("scatter") * 0.001);
        const bool isBackward = random.unipolar() < value ("backward") * 0.01f;
        const float half = halfHeight (random.bipolar() * value ("spread") * 0.01f), left = xOf (back), y = yOf (pitch);
        drawGrain (g, juce::Rectangle<float>::leftTopRightBottom (left, y - half, juce::jmax (left + 5.0f, xOf (back + value ("grainSize") * 0.001)), y + half), isBackward, 0.45f, false);
    }
}

void GrainStream::draw (juce::Graphics& g)
{
    // The recording, seen back from now or from the moment it was frozen.
    juce::Path sound;
    const float middle = bottom() * 0.5f, width = (float) getWidth();
    const auto tallAt = [&] (float x) { const float level = heard.at (secondsAt (x)); return level * level * bottom() * 0.34f; };
    sound.startNewSubPath (0.0f, middle);
    for (float x = 0.0f; x <= width; x += 3.0f) sound.lineTo (x, middle - tallAt (x));
    for (float x = width; x >= 0.0f; x -= 3.0f) sound.lineTo (x, middle + tallAt (x));
    sound.closeSubPath();
    const bool isFrozen = device.isOn ("freeze");
    g.setColour ((isFrozen ? juce::Colour (0xffbfe4ff) : juce::Colours::white).withAlpha (isFrozen ? 0.16f : 0.08f));
    g.fillPath (sound);

    if (grains.empty() && ! device.workspace.transport.isPlaying()) drawExample (g);

    for (auto& grain : grains)
    {
        // As loud as it is just then, and gone soon after its end.
        const double age = now - grain.born, along = juce::jlimit (0.0, 1.0, age / juce::jmax (0.02, (double) grain.seconds));
        const float window = along < 1.0 ? (float) std::sin (juce::MathConstants<double>::pi * juce::jlimit (0.12, 0.88, along)) : (float) juce::jmax (0.0, 0.36 * (1.0 - (age - grain.seconds) / afterglow));
        const float half = halfHeight (grain.side), left = xOf (delay() + grain.back), y = yOf (grain.semitones);
        const auto area = juce::Rectangle<float>::leftTopRightBottom (left, y - half, juce::jmax (left + 6.0f, xOf (delay() + grain.back + grain.seconds)), y + half);
        drawGrain (g, area, grain.isReversed, juce::jmax (0.0f, window * (0.45f + 0.55f * grain.strength)), true);
        if (along >= 1.0) continue;
        g.setColour (color::select.withAlpha (0.9f * window));
        const float at = (float) (grain.isReversed ? 1.0 - along : along);
        g.fillRect (juce::Rectangle<float> (area.getX() + at * area.getWidth() - 0.75f, area.getY() - 1.0f, 1.5f, area.getHeight() + 2.0f));
    }

    if (! isFrozen) return;
    g.setColour (juce::Colour (0xffbfe4ff));
    drawText (g, "Frozen", TextStyle::smallStrong, getLocalBounds().reduced (10, 5).removeFromTop (14));
}
}
