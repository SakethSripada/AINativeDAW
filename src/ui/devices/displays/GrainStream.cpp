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

// What is near gets the most room.
float GrainStream::xOf (double seconds) const           { return (float) (std::sqrt (juce::jlimit (0.0, 1.0, seconds / span)) * getWidth()); }
double GrainStream::secondsAt (float x) const           { const double share = juce::jlimit (0.0, 1.0, (double) x / getWidth()); return share * share * span; }
float GrainStream::yOf (double semitones) const         { return (float) (0.5 - 0.5 * juce::jlimit (-1.0, 1.0, semitones / mostSemitones)) * bottom(); }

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
    heard[next] = { clock, juce::jlimit (0.0f, 1.0f, 1.0f + (device.meter (0) + 3.0f) / 42.0f) };
    next = (next + 1) % heard.size();
    return true;
}

/** Wide and high enough for all grains that can come, and not much more. */
bool GrainStream::fitRuler()
{
    const double latest = 1.25 * (delay() + (value ("scatter") + value ("grainSize")) * 0.001);
    double wide = 0.5;
    while (wide < latest) wide *= 2.0;
    const double high = std::abs (value ("pitch")) + value ("pitchSpread") <= 13.0 ? 16.0 : 28.0;
    const bool isNew = std::exchange (span, wide) != wide;
    return std::exchange (mostSemitones, high) != high || isNew;
}

float GrainStream::halfHeight (float side) const        { return juce::jlimit (5.0f, 13.0f, (float) getHeight() * 0.05f) * (1.0f - 0.4f * std::abs (side)); }

void GrainStream::refresh()
{
    if (const double beats = device.workspace.scene.tempoAt (device.workspace.transport.position()); std::exchange (tempo, beats) != beats) renewShape();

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
    const juce::Point<float> at { juce::jmax (9.0f, xOf (start)), yOf (pitch) };
    const juce::Point<float> corner { juce::jmax (at.x + 16.0f, xOf (start + value ("scatter") * 0.001)), juce::jmin (bottom() - 8.0f, juce::jmax (at.y + 14.0f, yOf (pitch - value ("pitchSpread")))) };

    std::vector<Handle> result { { "Scatter and spread of pitch", corner, { "scatter", [this, start] (float x) { return juce::jlimit (0.0, 2000.0, (secondsAt (x) - start) * 1000.0); } },
                                   { "pitchSpread", [this, pitch] (float y) { return juce::jlimit (0.0, 24.0, pitch - semitonesAt (y)); } } } };
    if (isSynced()) result.push_back ({ "Pitch", at, {}, { "pitch", pitchAt } });
    else            result.push_back ({ "Time and pitch", at, { "time", [this] (float x) { return juce::jlimit (5.0, 4000.0, secondsAt (x) * 1000.0); } }, { "pitch", pitchAt } });
    return result;
}

void GrainStream::drawGround (juce::Graphics& g)
{
    const PixelGrid grid (g);
    for (double seconds : { span / 16.0, span / 8.0, span / 4.0, span / 2.0 })
    {
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRect (grid.down (xOf (seconds), 0.0f, bottom()));
        if (! hasLabels) continue;
        g.setColour (color::text3);
        drawText (g, (seconds < 0.1 ? juce::String (juce::roundToInt (seconds * 1000.0)) + " ms" : juce::String (seconds, seconds < 0.2 ? 3 : seconds < 1.0 ? 2 : 1) + " s") + " ago", TextStyle::small, { juce::roundToInt (xOf (seconds)) - 30, getHeight() - 15, 60, 14 }, juce::Justification::centred);
    }

    for (int semitones : { -24, -12, 0, 12, 24 })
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
    const float left = xOf (delay()), right = juce::jmax (left + 3.0f, xOf (delay() + value ("scatter") * 0.001 + value ("grainSize") * 0.001));
    const float top = yOf (value ("pitch") + value ("pitchSpread")) - halfHeight (0.0f) - 3.0f, low = yOf (value ("pitch") - value ("pitchSpread")) + halfHeight (0.0f) + 3.0f;
    const auto zone = juce::Rectangle<float>::leftTopRightBottom (left, top, right, low);
    g.setColour (device.color().withAlpha (0.07f));
    g.fillRoundedRectangle (zone, 6.0f);
    g.setColour (device.color().withAlpha (0.30f));
    g.drawRoundedRectangle (zone, 6.0f, 1.0f);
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
    if (! isReversed) return;
    g.setColour (tone.withAlpha (strength));
    g.strokePath (grain, juce::PathStrokeType (1.5f));
}

/** What one moment of the sound would leave behind, while nothing is played. */
void GrainStream::drawExample (juce::Graphics& g) const
{
    dsp::Random random (3);
    const int count = juce::jlimit (3, 18, juce::roundToInt (value ("grainRate") * 0.7f));
    for (int i = 0; i < count; ++i)
    {
        const double back = delay() + (double) random.unipolar() * value ("scatter") * 0.001, pitch = value ("pitch") + (double) random.bipolar() * value ("pitchSpread");
        const bool isBackward = random.unipolar() < value ("backward") * 0.01f;
        const float half = halfHeight (random.bipolar() * value ("spread") * 0.01f), left = xOf (back), y = yOf (pitch);
        drawGrain (g, juce::Rectangle<float>::leftTopRightBottom (left, y - half, juce::jmax (left + 5.0f, xOf (back + value ("grainSize") * 0.001)), y + half), isBackward, 0.45f, false);
    }
}

void GrainStream::draw (juce::Graphics& g)
{
    // The recording, seen back from now or from the moment it was frozen.
    juce::Path sound;
    std::array<juce::Point<float>, 720> edge;
    std::size_t numPoints = 0;
    const float middle = bottom() * 0.5f;
    float last = -2.0f, tallest = 0.0f;
    for (std::size_t i = 1; i <= heard.size(); ++i)
    {
        const auto& h = heard[(next + heard.size() - i) % heard.size()];
        const double age = clock - h.at;
        if (age > span) break;
        tallest = juce::jmax (tallest, h.level * h.level * bottom() * 0.34f);
        const float x = xOf (age);
        if (x - last < 1.5f) continue;                      // older ones lie closer than the screen can show
        edge[numPoints++] = { last = x, std::exchange (tallest, 0.0f) };
    }
    sound.startNewSubPath (0.0f, middle);
    for (std::size_t i = 0; i < numPoints; ++i) sound.lineTo (edge[i].x, middle - edge[i].y);
    for (std::size_t i = numPoints; i-- > 0;) sound.lineTo (edge[i].x, middle + edge[i].y);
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
