#include "EqGraph.h"
#include "ui/devices/ParameterText.h"
#include "dsp/devices/eq/EqCurve.h"
#include "ui/theme/Surface.h"
#include "ui/theme/TrackColours.h"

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

juce::Colour EqGraph::colourOf (int band)       { return trackPalette()[(std::size_t) (band * 5 % 12)].colour; }     // neighbours differ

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

    if (isDirty) updateCurves();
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
        const juce::Point<float> at { axis().xOf (dsp::SpectrumAnalyser::frequencyOf (bin)), levelY (sound.after()[(std::size_t) bin]) };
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

juce::Path EqGraph::pathOf (const EqSpectrum::Levels& levels, bool isClosed) const
{
    juce::Path path;
    const float bottom = (float) getHeight() + 2.0f;
    if (isClosed) path.startNewSubPath (0.0f, bottom);

    for (std::size_t i = 0; i < levels.size(); ++i)
    {
        const juce::Point<float> p { axis().xOf (dsp::SpectrumAnalyser::frequencyOf ((int) i)), levels[i] <= EqSpectrum::floor ? bottom : levelY (levels[i]) };
        if (i == 0 && ! isClosed) path.startNewSubPath (p);
        else                      path.lineTo (p);
    }

    if (isClosed)
    {
        path.lineTo ((float) getWidth(), bottom);
        path.closeSubPath();
    }

    return path;
}

void EqGraph::paint (juce::Graphics& g)
{
    g.fillAll (colour::well);
    FrequencyAxis::drawGrid (g, getLocalBounds());

    const PixelGrid grid (g);
    const int each = range / (range == 30 ? 3 : 2);
    for (int db = -range + each; db < range; db += each)
    {
        const int y = juce::roundToInt (yOf (db));
        g.setColour (db == 0 ? colour::outline : colour::lineBar);
        g.fillRect (grid.across (0.0f, (float) y, (float) getWidth()));
        g.setColour (colour::text3);
        drawText (g, db > 0 ? "+" + juce::String (db) : db < 0 ? juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) + juce::String (-db) : "0", TextStyle::small,
                  { getWidth() - 34, y - 15, 30, 14 }, juce::Justification::centredRight);
    }

    const auto track = device.colour();
    g.setColour (track.withAlpha (0.18f));
    g.fillPath (pathOf (sound.after(), true));
    g.setColour (track.withAlpha (0.6f));
    g.strokePath (pathOf (sound.after(), false), juce::PathStrokeType (1.0f));
    g.setColour (colour::textOff);
    g.strokePath (pathOf (sound.before(), false), juce::PathStrokeType (1.0f));

    if (sound.comparedDevice() != 0)
    {
        g.setColour (sound.comparedColour());
        g.strokePath (pathOf (sound.compared(), false), juce::PathStrokeType (1.5f));
    }

    for (int b = 0; b < dsp::eq::numBands; ++b)
        if (bands[(std::size_t) b].on && ! bandCurves[(std::size_t) b].empty())
        {
            g.setColour (colourOf (b).withAlpha (b == current ? 0.32f : 0.10f));
            g.fillPath (pathOf (bandCurves[(std::size_t) b], true));
        }

    // Bone, because the spectrum below has the colour of the track and each band one of its own.
    drawCurve (g, pathOf (total, false), colour::on, 0.0f, (float) getHeight(), false);

    if (! peaks.empty()) paintPeaks (g);

    for (int b = 0; b < dsp::eq::numBands; ++b) if (b != current && exists (b)) paintHandle (g, b);
    if (current >= 0 && exists (current)) paintHandle (g, current);

    if (freeBand() == 0 && current < 0 && ! grab)
    {
        g.setColour (colour::text3);
        drawText (g, "Double-click to add a band", TextStyle::body, getLocalBounds().withTrimmedTop (getHeight() / 2 + 10).withHeight (20), juce::Justification::centred);
    }

    finishWell (g, getLocalBounds().toFloat(), colour::panel);
}

void EqGraph::paintHandle (juce::Graphics& g, int band) const
{
    const auto& b = bands[(std::size_t) band];
    const auto centre = handleOf (band);
    const auto circle = juce::Rectangle<float> (15.0f, 15.0f).withCentre (centre);

    // Where the gain goes when the band is loud.
    if (b.on && b.dynamicRangeDb != 0.0 && hasGain (b.type))
    {
        const float end = juce::jlimit (2.0f, (float) getHeight() - 2.0f, yOf (b.gainDb + b.dynamicRangeDb));
        g.setColour (colourOf (band));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (centre.x - 0.75f, juce::jmin (end, centre.y), centre.x + 0.75f, juce::jmax (end, centre.y)));
        drawPill (g, { centre.x - 5.0f, end - 1.0f, 10.0f, 2.0f }, colourOf (band));
    }

    drawHandle (g, centre, b.on ? colourOf (band) : colour::thumb, 15.0f);

    if (band == current || band == hovered)
    {
        g.setColour (band == current ? colour::select : colour::text2);
        g.drawEllipse (circle.expanded (2.5f), 1.5f);
    }

    g.setColour (b.on ? colour::ink : colour::text2);
    drawText (g, juce::String (band + 1), TextStyle::tight, circle.expanded (3.0f, 0.0f).toNearestInt(), juce::Justification::centred);
}

void EqGraph::paintPeaks (juce::Graphics& g) const
{
    for (int bin : peaks)
    {
        const double hz = dsp::SpectrumAnalyser::frequencyOf (bin);
        const juce::Point<float> at { axis().xOf (hz), levelY (sound.after()[(std::size_t) bin]) };
        const auto label = juce::Rectangle<float> (at.x - 24.0f, at.y - 22.0f, 48.0f, 14.0f).constrainedWithin (getLocalBounds().toFloat());
        drawHandle (g, at, colour::on, 6.0f);
        fillRounded (g, label, colour::on, size::radiusItem);
        g.setColour (colour::ink);
        drawText (g, frequencyText (hz), TextStyle::small, label.toNearestInt(), juce::Justification::centred);
    }
}
}
