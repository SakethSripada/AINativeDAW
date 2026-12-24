#include "EqGraph.h"
#include "ui/devices/ParameterText.h"
#include "dsp/devices/eq/EqCurve.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
using dsp::eq::PerBand;

EqGraph::EqGraph (ShownDevice& d) : device (d), sound (d)
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    device.read (values);

    for (int b = 0; b < dsp::eq::numBands && current < 0; ++b)
        if (exists (b)) current = b;
}

juce::Colour EqGraph::colorOf (int band)
{
    static constexpr std::array<juce::uint32, 5> all { 0xffff8f7a, 0xffffc35c, 0xffb6dd6a, 0xff5fcbe6, 0xffb79cff };
    return juce::Colour (all[(std::size_t) band % all.size()]);
}

const std::array<EqGraph::Zone, 6>& EqGraph::zones()
{
    static constexpr std::array<Zone, 6> all {{ { "Sub", 20, 60 }, { "Bass", 60, 200 }, { "Low mids", 200, 600 }, { "Mids", 600, 2000 }, { "Presence", 2000, 6000 }, { "Air", 6000, 20000 } }};
    return all;
}

int EqGraph::zoneOf (double hz)
{
    int zone = 0;
    while (zone < 5 && hz >= zones()[(std::size_t) zone].to) ++zone;
    return zone;
}

void EqGraph::setSmall (bool s)
{
    if (std::exchange (isSmall, s) == s) return;
    ground.invalidate();
    isStale = true;
}

std::vector<int> EqGraph::usedBands() const
{
    std::vector<int> used;
    for (int b = 0; b < dsp::eq::numBands; ++b) if (exists (b)) used.push_back (b);
    return used;
}

void EqGraph::setCurrentBand (int band)
{
    if (std::exchange (current, band) == band) return;
    isStale = true;                                                 // the curve is the one of its channel
    if (onBandChosen) onBandChosen();
}

/** A band that is switched off stays as long as it has been set to something. */
bool EqGraph::exists (int band) const
{
    if (values.empty()) return false;

    for (auto p : { PerBand::on, PerBand::type, PerBand::frequency, PerBand::gain, PerBand::q })
        if (const auto i = dsp::eq::indexOf (band, p); std::abs (values[i] - device.info ((int) i).defaultValue) > 1.0e-3f * juce::jmax (1.0f, std::abs (values[i])))
            return true;

    return false;
}

int EqGraph::freeBand() const
{
    for (int b = 0; b < dsp::eq::numBands; ++b) if (! exists (b)) return b;
    return -1;
}

juce::Point<float> EqGraph::handleOf (int band) const
{
    const auto& b = bands[(std::size_t) band];
    const float margin = 9.0f;
    return { juce::jlimit (margin, (float) getWidth() - margin, axis().xOf (b.hz)),
             juce::jlimit (margin, (float) getHeight() - margin, yOf (hasGain (b.type) ? b.gainDb : 0.0)) };
}

int EqGraph::bandAt (juce::Point<float> p) const
{
    int nearest = -1;
    float distance = 12.0f;

    for (int b = 0; b < dsp::eq::numBands; ++b)
        if (exists (b))
            if (const float d = handleOf (b).getDistanceFrom (p); d < distance || (d <= distance && b == current))
            {
                nearest = b;
                distance = d;
            }

    return nearest;
}

bool EqGraph::isOnCurve (juce::Point<float> p) const
{
    const auto i = (std::size_t) juce::jlimit (0, juce::jmax (0, (int) total.size() - 1), juce::roundToInt (p.x / step));
    return i < total.size() && std::abs (yOf (total[i]) - p.y) < 6.0f;
}

//==============================================================================
void EqGraph::refresh()
{
    bool isDirty = device.read (values) || std::exchange (isStale, false);

    for (std::size_t b = 0; b < dynamicGain.size(); ++b)
        if (const float now = device.meter (b); std::abs (now - dynamicGain[b]) > 0.05f)
        {
            dynamicGain[b] = now;
            isDirty = true;
        }

    if (isDirty)
    {
        updateCurves();
        curves.invalidate();
    }
    const bool hasMoved = sound.update();

    if (restingAt && peaks.empty() && ! grab && juce::Time::getMillisecondCounterHiRes() - restingSince > 400.0) findPeaks();
    if (isDirty || hasMoved) repaint();
}

void EqGraph::updateCurves()
{
    if (values.empty() || getWidth() <= 0) return;

    const auto count = (std::size_t) (getWidth() / step + 2);
    std::vector<float> frequencies (count);
    for (std::size_t i = 0; i < count; ++i) frequencies[i] = (float) axis().frequencyAt ((float) (i * step));

    // While it plays the curve moves with the dynamic bands. The handles stay.
    auto moving = bands;
    const double rate = device.sampleRate();

    for (int b = 0; b < dsp::eq::numBands; ++b)
    {
        const auto i = (std::size_t) b;
        bands[i] = dsp::eq::bandFromValues (values, b);
        moving[i] = bands[i];
        moving[i].gainDb += dynamicGain[i];
        bandCurves[i].clear();
        if (! exists (b)) continue;

        auto alone = moving[i];
        alone.on = true;
        bandCurves[i].resize (count);
        dsp::eq::responseDb ({ &alone, 1 }, rate, alone.channel, frequencies, bandCurves[i]);
    }

    if (current >= 0 && ! exists (current)) setCurrentBand (-1);

    total.resize (count);
    dsp::eq::responseDb (moving, rate, current >= 0 ? bands[(std::size_t) current].channel : dsp::eq::ChannelMode::stereo, frequencies, total);

    const auto sum = pathOf (total, false);
    juce::PathStrokeType (7.0f).createStrokedPath (sumLight, sum);
    juce::PathStrokeType (2.1f).createStrokedPath (sumLine, sum, {}, 2.0f);
}

/** The loudest places of the spectrum, at least a third of an octave apart. */
void EqGraph::findPeaks()
{
    const auto& levels = sound.after();
    std::vector<int> found;

    for (int i = 2; i + 2 < (int) levels.size(); ++i)
    {
        const auto at = [&] (int bin) { return levels[(std::size_t) bin]; };
        if (at (i) > -70.0f && at (i) >= at (i - 1) && at (i) > at (i + 1) && at (i) > juce::jmin (at (i - 2), at (i + 2)) + 1.0f) found.push_back (i);
    }

    std::stable_sort (found.begin(), found.end(), [&] (int a, int b) { return levels[(std::size_t) a] > levels[(std::size_t) b]; });

    for (int bin : found)
        if (peaks.size() < 5 && std::none_of (peaks.begin(), peaks.end(), [&] (int p) { return std::abs (p - bin) < 8; }))
            peaks.push_back (bin);

    if (! peaks.empty()) repaint();
}

void EqGraph::clearPeaks()
{
    if (! peaks.empty()) repaint();
    peaks.clear();
}

int EqGraph::peakAt (juce::Point<float> p) const
{
    for (int bin : peaks)
    {
        const juce::Point<float> at { axis().xOf (dsp::SpectrumAnalyzer::frequencyOf (bin)), levelY (sound.after()[(std::size_t) bin]) };
        if (at.getDistanceFrom (p) < 10.0f || juce::Rectangle<float> (at.x - 24.0f, at.y - 24.0f, 48.0f, 18.0f).contains (p)) return bin;
    }

    return -1;
}

//==============================================================================
juce::Path EqGraph::pathOf (const Curve& curve, bool isClosed) const
{
    juce::Path path;
    path.preallocateSpace ((int) curve.size() * 3 + 12);
    if (isClosed) path.startNewSubPath (0.0f, yOf (0.0));

    for (std::size_t i = 0; i < curve.size(); ++i)
    {
        const juce::Point<float> p { (float) (i * step), juce::jlimit (-4.0f, (float) getHeight() + 4.0f, yOf (curve[i])) };
        if (i == 0 && ! isClosed) path.startNewSubPath (p);
        else                      path.lineTo (p);
    }

    if (isClosed)
    {
        path.lineTo ((float) (curve.size() * step), yOf (0.0));
        path.closeSubPath();
    }

    return path;
}

juce::Path EqGraph::pathOf (const SpectrumLevels& levels) const
{
    const float bottom = (float) getHeight() + 2.0f;
    return spectrumPath (levels, (float) getWidth(), levels.back(), [&] (float level) { return level <= EqSpectrum::floor ? bottom : levelY (level); });
}

void EqGraph::paintGround (juce::Graphics& g) const
{
    drawGlass (g, getLocalBounds(), device.look(), 0.10f);
    const auto white = juce::Colours::white;
    const float height = (float) getHeight();
    const PixelGrid grid (g);

    for (std::size_t i = 0; i < zones().size(); ++i)
    {
        const auto& zone = zones()[i];
        const auto area = juce::Rectangle<float>::leftTopRightBottom (axis().xOf (zone.from), 0.0f, axis().xOf (zone.to), height);
        g.setColour (white.withAlpha (0.018f));
        if (i % 2 != 0) g.fillRect (area);
        g.setColour (color::text3);
        drawText (g, zone.name, isSmall ? TextStyle::tiny : TextStyle::small, area.toNearestInt().withHeight (isSmall ? 18 : 24).withTrimmedTop (4), juce::Justification::centred);
    }

    for (int hz : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 })
    {
        g.setColour (white.withAlpha (0.045f));
        g.fillRect (grid.down (axis().xOf (hz), 0.0f, height));
        if (isSmall && hz != 100 && hz != 1000 && hz != 10000) continue;
        g.setColour (color::text3);
        drawText (g, hz >= 1000 ? juce::String (hz / 1000) + "k" : juce::String (hz), TextStyle::small, { juce::roundToInt (axis().xOf (hz)) + 4, getHeight() - 17, 30, 14 });
    }

    const int each = range / (range == 6 ? 2 : 3);
    for (int db = -range + each; db < range; db += each)
    {
        const float y = yOf (db);
        g.setColour (white.withAlpha (db == 0 ? 0.13f : 0.035f));
        g.fillRect (grid.across (0.0f, y, (float) getWidth()));
        if (isSmall || db == 0) continue;
        g.setColour (color::text3);
        drawText (g, (db > 0 ? juce::String ("+") : juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"))) + juce::String (std::abs (db)), TextStyle::small, { getWidth() - 42, juce::roundToInt (y) - 15, 34, 14 }, juce::Justification::centredRight);
    }
}

void EqGraph::paintCurves (juce::Graphics& g) const
{
    for (int b = 0; b < dsp::eq::numBands; ++b)
    {
        const auto& curve = bandCurves[(std::size_t) b];
        if (! bands[(std::size_t) b].on || curve.empty()) continue;
        g.setColour (colorOf (b).withAlpha (b == current ? 0.34f : 0.15f));
        g.fillPath (pathOf (curve, true));
        if (b != current) continue;
        g.setColour (colorOf (b).withAlpha (0.8f));
        g.strokePath (pathOf (curve, false), juce::PathStrokeType (1.1f));
    }
}

void EqGraph::paint (juce::Graphics& g)
{
    // The bands are kept with the ground under them: copying one opaque picture is much quicker than blending a second.
    curves.paint (g, getLocalBounds(), true, [this] (juce::Graphics& onto)
    {
        ground.paint (onto, getLocalBounds(), true, [this] (juce::Graphics& to) { paintGround (to); });
        paintCurves (onto);
    });

    const auto loudest = [] (const SpectrumLevels& levels) { return *std::ranges::max_element (levels); };
    const auto accent = device.color();
    if (loudest (sound.after()) > EqSpectrum::floor)
    {
        const auto line = pathOf (sound.after());
        auto area = line;
        area.lineTo ((float) getWidth(), (float) getHeight() + 2.0f);
        area.lineTo (0.0f, (float) getHeight() + 2.0f);
        area.closeSubPath();
        g.setGradientFill (juce::ColourGradient::vertical (accent.withAlpha (0.30f), (float) getHeight() * 0.3f, accent.withAlpha (0.05f), (float) getHeight()));
        g.fillPath (area);
        g.setColour (accent.withAlpha (0.55f));
        g.strokePath (line, juce::PathStrokeType (1.1f));
    }

    const bool isComparing = sound.comparedDevice() != 0;
    if (const auto& behind = isComparing ? sound.compared() : sound.before(); loudest (behind) > EqSpectrum::floor)
    {
        g.setColour (isComparing ? sound.comparedColor() : juce::Colours::white.withAlpha (0.16f));
        g.strokePath (pathOf (behind), juce::PathStrokeType (isComparing ? 1.5f : 1.0f));
    }

    // White, because each band has a color of its own and the spectrum has that of the device.
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.fillPath (sumLight);
    g.setColour (juce::Colours::white);
    g.fillPath (sumLine);

    if (! peaks.empty()) paintPeaks (g);

    for (int b = 0; b < dsp::eq::numBands; ++b) if (b != current && exists (b)) paintHandle (g, b);
    if (current >= 0 && exists (current)) paintHandle (g, current);

    if (usedBands().empty() && ! grab)
    {
        g.setColour (color::text2);
        drawText (g, "Double-click to add a band", TextStyle::body, getLocalBounds().withTrimmedTop (getHeight() / 2 + 10).withHeight (20), juce::Justification::centred);
    }

    finishGlass (g, getLocalBounds(), colorBehind (*this, 0), colorBehind (*this, getHeight() - 1));
}

void EqGraph::paintHandle (juce::Graphics& g, int band) const
{
    const auto& b = bands[(std::size_t) band];
    const auto center = handleOf (band);
    const float diameter = isSmall ? 13.0f : 18.0f;
    const auto circle = juce::Rectangle<float> (diameter, diameter).withCentre (center);

    // Where the gain goes when the band is loud.
    if (b.on && b.dynamicRangeDb != 0.0 && hasGain (b.type))
    {
        const float end = juce::jlimit (2.0f, (float) getHeight() - 2.0f, yOf (b.gainDb + b.dynamicRangeDb));
        g.setColour (colorOf (band));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (center.x - 0.75f, juce::jmin (end, center.y), center.x + 0.75f, juce::jmax (end, center.y)));
        drawPill (g, { center.x - 5.0f, end - 1.0f, 10.0f, 2.0f }, colorOf (band));
    }

    if (band == current) drawDot (g, center, diameter + 18.0f, colorOf (band).withAlpha (0.22f));
    drawHandle (g, center, b.on ? colorOf (band) : color::thumb, diameter);

    if (band == current || band == hovered)
    {
        g.setColour (band == current ? color::select : color::text2);
        g.drawEllipse (circle.expanded (3.5f), 1.4f);
    }

    g.setColour (b.on ? color::ink : color::text2);
    drawText (g, juce::String (band + 1), isSmall ? TextStyle::tiny : TextStyle::smallStrong, circle.expanded (3.0f, 0.0f).toNearestInt(), juce::Justification::centred);
}

void EqGraph::paintPeaks (juce::Graphics& g) const
{
    for (int bin : peaks)
    {
        const double hz = dsp::SpectrumAnalyzer::frequencyOf (bin);
        const juce::Point<float> at { axis().xOf (hz), levelY (sound.after()[(std::size_t) bin]) };
        const auto label = juce::Rectangle<float> (at.x - 24.0f, at.y - 22.0f, 48.0f, 14.0f).constrainedWithin (getLocalBounds().toFloat());
        drawHandle (g, at, color::on, 6.0f);
        fillRounded (g, label, color::on, size::radiusItem);
        g.setColour (color::ink);
        drawText (g, frequencyText (hz), TextStyle::small, label.toNearestInt(), juce::Justification::centred);
    }
}
}
