#include "BassHit.h"
#include "dsp/core/Math.h"
#include "model/MusicalKey.h"
#include "ui/theme/Surface.h"
#include <cmath>

namespace daw::ui
{
namespace
{
constexpr double bend = 1.9;                                    // of the scale of time
const juce::Colour cream (0xffffd2a6), glowing (0xffff9a5e);
}

BassHit::BassHit (ShownDevice& d) : DeviceDisplay (d)       { keepLayers (0.22f); }

float BassHit::xOf (double seconds) const       { return inset + ((float) getWidth() - 2.0f * inset) * (float) std::pow (juce::jlimit (0.0, 1.0, seconds / span), 1.0 / bend); }
double BassHit::timeAt (float x) const          { return span * std::pow (juce::jlimit (0.0, 1.0, (double) ((x - inset) / ((float) getWidth() - 2.0f * inset))), bend); }

float BassHit::semitonesAt (double seconds) const
{
    return value ("punch") * (float) std::exp (-1000.0 * seconds / value ("punchTime")) + value ("drop") * (float) std::exp (-1000.0 * seconds / value ("dropTime"));
}

void BassHit::valuesChanged()
{
    span = 0.25;
    while (span < length() * 1.02) span *= 2.0;

    // A long note has nothing up high that a drawing this wide could show.
    const double rate = span <= 2.0 ? 48000.0 : span <= 8.0 ? 24000.0 : 12000.0;
    constexpr int blockSize = 512;
    for (int i = 0; i < device.numParameters(); ++i) spare->setParameter ((std::size_t) i, device.value (i));
    spare->setParameter (dsp::bass808::level, 0.0f);
    spare->prepare ({ rate, blockSize });

    const int frames = ((int) (span * rate) / blockSize + 1) * blockSize;
    std::vector<float> left ((std::size_t) frames), right (left);
    const dsp::NoteEvent on { .pitch = (float) drawnKey, .velocity = 1.0f };
    for (int start = 0; start < frames; start += blockSize)
    {
        dsp::Block block { .left = left.data() + start, .right = right.data() + start, .numSamples = blockSize };
        if (start == 0) block.events = { &on, 1 };
        spare->process (block);
    }

    const auto range = juce::FloatVectorOperations::findMinAndMax (left.data(), frames);
    const float peak = juce::jmax (0.001f, -range.getStart(), range.getEnd());
    const int count = juce::jmax (2, 2 * (getWidth() - juce::roundToInt (2.0f * inset)));
    columns.assign ((std::size_t) count, {});
    const auto timeOf = [&] (int i) { return span * std::pow ((double) i / count, bend); };
    for (int i = 0; i < count; ++i)
    {
        const int from = juce::jmin (frames - 1, (int) (timeOf (i) * rate)), to = juce::jlimit (from + 1, frames, (int) (timeOf (i + 1) * rate));
        const auto part = juce::FloatVectorOperations::findMinAndMax (left.data() + from, to - from);
        columns[(std::size_t) i] = { part.getStart() / peak, part.getEnd() / peak, 0.0f };
    }

    // As wide as the slowest wave, so that it follows the peaks and not the wave itself.
    constexpr double window = 0.014;
    for (int i = 0, first = 0, last = 0; i < count; ++i)
    {
        while (timeOf (first) < timeOf (i) - window) ++first;
        while (last < count && timeOf (last) < timeOf (i) + window) ++last;
        for (int k = first; k < last; ++k) columns[(std::size_t) i].around = juce::jmax (columns[(std::size_t) i].around, columns[(std::size_t) k].high, -columns[(std::size_t) k].low);
    }

    // The mean of its neighbors, without the steps.
    std::vector<double> sums ((std::size_t) count + 1);
    for (int i = 0; i < count; ++i) sums[(std::size_t) i + 1] = sums[(std::size_t) i] + columns[(std::size_t) i].around;
    for (int i = 0, first = 0, last = 0; i < count; ++i)
    {
        while (timeOf (first) < timeOf (i) - window) ++first;
        while (last < count && timeOf (last) < timeOf (i) + window) ++last;
        columns[(std::size_t) i].around = (float) ((sums[(std::size_t) last] - sums[(std::size_t) first]) / (last - first));
    }
}

void BassHit::refresh()
{
    DeviceDisplay::refresh();
    notes.update (device, secondsNow());
    const auto before = std::exchange (now, movement());
    if (before == now) return;
    for (float x : { before.x, now.x }) if (x >= 0.0f) repaint (juce::roundToInt (x) - 8, 0, 16, getHeight());
    repaint (readoutArea());
}

BassHit::Now BassHit::movement() const
{
    Now result { drawnKey, -1.0f, dsp::pitchToHz (pitchOf (drawnKey)) };
    const auto* note = notes.latest();
    if (note == nullptr) return result;
    const bool isLetGo = device.choice ("mode") == (int) dsp::bass808::PlayMode::gate && note->sinceRelease * 1000.0 > value ("release");
    if (note->age > length() || isLetGo) return result;
    return { note->key, xOf (note->age), std::round (10.0 * dsp::pitchToHz (pitchOf (note->key) + semitonesAt (note->age))) * 0.1 };
}

std::vector<DeviceDisplay::Handle> BassHit::handles() const
{
    const double punchTime = value ("punchTime") * 0.001, dropTime = value ("dropTime") * 0.001;

    // Pixels stand for semitones as they did when the drag began, although the scale follows the values.
    const auto level = [this] (const char* id, double rest, double times = 1.0)
    {
        return Axis { id, [from = bottom(), scale = highest() / ((float) getHeight() * 0.66f), rest, times] (float y) { return ((double) ((from - y) * scale) - rest) * times; } };
    };
    // And so do they for time, although a longer note is drawn smaller.
    const auto time = [this] (const char* id, double before = 0.0)
    {
        return Axis { id, [width = (float) getWidth() - 2.0f * inset, whole = span, before] (float x) { return 1000.0 * whole * std::pow (juce::jlimit (0.0, 1.0, (double) ((x - inset) / width)), bend) - before; } };
    };

    return { { "Punch", { inset, yOf (value ("punch") + value ("drop")) }, {}, level ("punch", value ("drop")) },
             { "Punch time", { xOf (punchTime), yOf (semitonesAt (punchTime)) }, time ("punchTime"), {} },
             { "Drop", { xOf (dropTime), yOf (value ("drop") * std::exp (-1.0f)) }, time ("dropTime"), level ("drop", 0.0, std::exp (1.0)) },
             { "Length", { xOf (length()), 0.0f }, time ("decay", value ("hold")), {}, true } };
}

void BassHit::press (const juce::MouseEvent& e)             { if (! e.mods.isPopupMenu()) player.play (drawnKey, 110); }

void BassHit::mouseUp (const juce::MouseEvent& e)
{
    player.release();
    DeviceDisplay::mouseUp (e);
}

void BassHit::drawShape (juce::Graphics& g)
{
    if (columns.empty()) return;
    const float width = (float) getWidth(), height = (float) getHeight(), middle = height * 0.52f, reach = height * 0.36f;
    const auto tint = device.color();
    const auto outline = [&] (auto&& highOf, auto&& lowOf)
    {
        juce::Path p;
        const int last = (int) columns.size() - 1;
        const auto x = [] (int i) { return inset + 0.5f * (float) i; };
        p.startNewSubPath (x (0), middle);
        for (int i = 0; i <= last; ++i) p.lineTo (x (i), middle - highOf (columns[(std::size_t) i]) * reach);
        for (int i = last; i >= 0; --i) p.lineTo (x (i), middle - lowOf (columns[(std::size_t) i]) * reach);
        p.closeSubPath();
        return p;
    };

    // Its weight, around it.
    g.setColour (tint.withAlpha (0.055f));
    for (int i = 4; i >= 1; --i)
    {
        const float larger = 1.0f + 0.055f * (float) i;
        g.fillPath (outline ([&] (auto& c) { return c.around * larger; }, [&] (auto& c) { return -c.around * larger; }));
    }

    const auto wave = outline ([] (auto& c) { return juce::jmax (0.0f, c.high); }, [] (auto& c) { return juce::jmin (0.0f, c.low); });
    juce::ColourGradient fire (cream, inset, 0.0f, tint.darker (0.55f), width - inset, 0.0f, false);
    fire.addColour (0.10, glowing);
    fire.addColour (0.35, tint);
    fire.multiplyOpacity (0.88f);
    g.setGradientFill (fire);
    g.fillPath (wave);
    g.setColour (juce::Colours::white.withAlpha (0.16f));
    g.fillRect (PixelGrid (g).across (inset, middle, width - 2.0f * inset));

    juce::Path fall;
    fall.startNewSubPath (inset, yOf (semitonesAt (0.0)));
    for (float x = inset + 1.0f; x <= width - inset; x += 1.0f) fall.lineTo (x, yOf (semitonesAt (timeAt (x))));
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.strokePath (fall, juce::PathStrokeType (3.4f));
    g.setColour (juce::Colours::white.withAlpha (0.80f));
    g.strokePath (fall, juce::PathStrokeType (1.4f));

    float free = 0.0f;
    for (double seconds : { 0.02, 0.05, 0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0 })
    {
        const float x = xOf (seconds);
        if (seconds >= span || x + 40.0f > width || x < free) continue;
        g.setColour (juce::Colours::white.withAlpha (0.22f));
        g.fillRect (PixelGrid (g).down (x, height - 18.0f, 5.0f));
        g.setColour (color::text3);
        drawText (g, seconds < 1.0 ? juce::String (juce::roundToInt (seconds * 1000.0)) + " ms" : juce::String (juce::roundToInt (seconds)) + " s", TextStyle::small, { juce::roundToInt (x) + 4, getHeight() - 18, 44, 14 });
        free = x + 48.0f;
    }
}

void BassHit::draw (juce::Graphics& g)
{
    if (now.x >= 0.0f)
        within (g, { now.x - 8.0f, 0.0f, 16.0f, (float) getHeight() }, [&]
        {
            g.setColour (color::select.withAlpha (0.85f));
            g.fillRect (now.x - 0.5f, 0.0f, 1.0f, (float) getHeight() - 20.0f);
            drawDot (g, { now.x, yOf (semitonesAt (timeAt (now.x))) }, 7.0f, color::modulation);
        });

    auto area = readoutArea();
    g.setColour (color::text);
    drawText (g, pitchName (juce::roundToInt (pitchOf (now.key))), getHeight() > 170 ? TextStyle::readout : TextStyle::display, area.removeFromTop (26), juce::Justification::centredRight);
    g.setColour (color::text2);
    drawText (g, juce::String (now.hertz, 1) + " Hz", TextStyle::small, area.withHeight (15), juce::Justification::centredRight);
}
}
