#include "EqGraph.h"
#include "ui/devices/ParameterText.h"
#include "ui/support/CanvasDrag.h"
#include "ui/support/PointerMenu.h"

/** What the pointer and the keys do in the graph of an equalizer. */
namespace daw::ui
{
using dsp::eq::BandType;

void EqGraph::mouseMove (const juce::MouseEvent& e)
{
    const int band = bandAt (e.position);
    if (std::exchange (hovered, band) != band) repaint();
    setMouseCursor (band >= 0 || peakAt (e.position) >= 0 ? juce::MouseCursor::PointingHandCursor
                              : isOnCurve (e.position)    ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::NormalCursor);

    if (band >= 0 || isOnCurve (e.position))
    {
        restingAt.reset();
        return clearPeaks();
    }

    // Moving on to a label must not take it away.
    if (! peaks.empty() || (restingAt && restingAt->getDistanceFrom (e.position) < 3.0f)) return;
    restingAt = e.position;
    restingSince = juce::Time::getMillisecondCounterHiRes();
}

void EqGraph::mouseExit (const juce::MouseEvent&)
{
    restingAt.reset();
    clearPeaks();
    if (std::exchange (hovered, -1) != -1) repaint();
}

std::vector<ShownDevice::Value> EqGraph::valuesOf (int band, const dsp::eq::BandSettings& b) const
{
    return { { idOf (band, "on"), 1.0 }, { idOf (band, "type"), (double) b.type }, { idOf (band, "freq"), b.hz },
             { idOf (band, "gain"), b.gainDb }, { idOf (band, "q"), b.q }, { idOf (band, "slope"), (double) b.slope } };
}

void EqGraph::startNewBand (double hz, double gain, double q, juce::Point<float> at)
{
    const int band = freeBand();
    if (band < 0) return device.workspace.report (Error { "all 24 bands are in use" });

    Grab g;
    g.band = band;
    g.isNew = true;
    g.last = at;
    g.start.hz = hz;
    g.start.gainDb = gain;
    g.start.q = q;
    if (hz < 35.0)         g.start.type = BandType::lowCut;
    else if (hz > 13000.0) g.start.type = BandType::highCut;
    if (! hasGain (g.start.type)) g.start.gainDb = 0.0;

    device.begin ("Add band");
    if (! device.isChanging()) return;
    device.change (valuesOf (band, g.start));
    device.read (values);
    grab = g;
    setCurrentBand (band);
}

void EqGraph::addBand()
{
    ValueControl::finishWheelEdit();
    // The ends count as neighbors, but a new band shouldn't sit on one of them.
    std::vector<float> places { axis().xOf (40.0), axis().xOf (12000.0) };
    for (int b : usedBands()) places.push_back (axis().xOf (values[dsp::eq::indexOf (b, dsp::eq::PerBand::frequency)]));
    std::ranges::sort (places);

    float place = axis().xOf (1000.0), widest = 0.0f;
    if (places.size() > 2)
        for (std::size_t i = 1; i < places.size(); ++i)
            if (const float gap = places[i] - places[i - 1]; gap > widest)
            {
                widest = gap;
                place = (places[i] + places[i - 1]) * 0.5f;
            }

    startNewBand (juce::roundToInt (axis().frequencyAt (place)), 0.0, 1.0, {});
    if (grab) device.end (true);
    grab.reset();
}

void EqGraph::mouseDown (const juce::MouseEvent& e)
{
    ValueControl::finishWheelEdit();
    grabKeyboardFocus();
    const int band = bandAt (e.position);

    if (band >= 0) setCurrentBand (band);
    if (e.mods.isPopupMenu())
    {
        if (band >= 0) showBandMenu (band);
        return;
    }

    if (e.getNumberOfClicks() > 1) return;

    if (band >= 0)
    {
        Grab g;
        g.band = band;
        g.start = bands[(std::size_t) band];
        g.start.gainDb = device.value (idOf (band, "gain"));        // without the scale for all bands
        g.last = e.position;
        g.isListening = e.mods.isAltDown();
        grab = g;

        if (g.isListening)
        {
            device.begin ("Move band");
            device.change ({ { idOf (band, "solo"), 1.0 } });
        }
    }
}

void EqGraph::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;

    if (! grab)
    {
        if (! isRealDrag (e) || e.getNumberOfClicks() > 1) return;
        const auto from = e.mouseDownPosition;

        if (const int bin = peakAt (from); bin >= 0) startNewBand (dsp::SpectrumAnalyzer::frequencyOf (bin), 0.0, 4.0, from);
        else if (isOnCurve (from))                   startNewBand (axis().frequencyAt (from.x), 0.0, 1.0, from);
        if (! grab) return;
        clearPeaks();
    }

    auto& g = *grab;

    if (! device.isChanging())
    {
        if (g.moved != juce::Point<float>() || g.isListening || g.isNew) return;       // taken back with Escape
        if (! isRealDrag (e)) return;
        device.begin ("Move band");
    }

    g.moved += (e.position - g.last) * (e.mods.isShiftDown() ? 0.1f : 1.0f);
    g.last = e.position;
    auto moved = g.moved;
    if (e.mods.isCtrlDown()) (std::abs (moved.x) > std::abs (moved.y) ? moved.y : moved.x) = 0.0f;

    auto now = g.start;
    now.hz = juce::jlimit (FrequencyAxis::lowest, FrequencyAxis::highest, axis().frequencyAt (axis().xOf (g.start.hz) + moved.x));
    if (hasGain (now.type)) now.gainDb = juce::jlimit (-30.0, 30.0, g.start.gainDb - moved.y / getHeight() * 2.0 * range);

    auto changes = g.isNew ? valuesOf (g.band, now)
                           : std::vector<ShownDevice::Value> { { idOf (g.band, "freq"), now.hz }, { idOf (g.band, "gain"), now.gainDb } };
    if (g.isListening) changes.push_back ({ idOf (g.band, "solo"), 1.0 });
    device.change (changes);
}

void EqGraph::mouseUp (const juce::MouseEvent&)
{
    const auto was = std::exchange (grab, {});
    if (! was || ! device.isChanging()) return;

    // Listening ends with the press, and only a move stays.
    const bool shouldKeep = was->isNew || was->moved != juce::Point<float>();
    if (was->isListening && shouldKeep)
        device.change ({ { idOf (was->band, "freq"), device.value (idOf (was->band, "freq")) }, { idOf (was->band, "gain"), device.value (idOf (was->band, "gain")) } });
    device.end (shouldKeep);
}

void EqGraph::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    if (const int band = bandAt (e.position); band >= 0) return device.set (idOf (band, "gain"), 0.0);

    startNewBand (juce::jlimit (FrequencyAxis::lowest, FrequencyAxis::highest, axis().frequencyAt (e.position.x)), decibelsAt (e.position.y), 1.0, e.position);
    if (grab) device.end (true);
    grab.reset();
}

void EqGraph::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (const int band = bandAt (e.position); band >= 0) setCurrentBand (band);
    if (current >= 0 && ! grab && onWheel) onWheel (e, wheel);
}

bool EqGraph::keyPressed (const juce::KeyPress& key)
{
    if (current < 0 || grab || (key != juce::KeyPress::deleteKey && key != juce::KeyPress::backspaceKey)) return false;
    removeBand (current);
    return true;
}

/** Back to how every band starts, so it can be used again. */
void EqGraph::removeBand (int band)
{
    std::vector<ShownDevice::Value> changes;

    for (int p = 0; p < dsp::eq::numPerBand; ++p)
    {
        const auto& info = device.info ((int) dsp::eq::indexOf (band, (dsp::eq::PerBand) p));
        changes.push_back ({ std::string (info.id), info.defaultValue });
    }

    device.set (std::move (changes), "Delete band");
}

void EqGraph::showBandMenu (int band)
{
    juce::PopupMenu menu;

    const auto addChoices = [&] (const char* title, const char* parameter)
    {
        const auto id = idOf (band, parameter);
        const auto& choices = device.info (device.indexOf (id)).choices;
        juce::PopupMenu sub;
        for (std::size_t i = 0; i < choices.size(); ++i)
            sub.addItem (toJuce (choices[i]), true, device.choice (id) == (int) i, [this, id, i] { device.set (id, (double) i); });
        menu.addSubMenu (title, sub);
    };

    const auto type = bands[(std::size_t) band].type;
    addChoices ("Shape", "type");
    if (type == BandType::lowCut || type == BandType::highCut) addChoices ("Slope", "slope");
    addChoices ("Channel", "channel");
    menu.addSeparator();

    const bool isOn = bands[(std::size_t) band].on;
    menu.addItem (isOn ? "Turn off" : "Turn on", [this, band, isOn] { device.set (idOf (band, "on"), isOn ? 0.0 : 1.0); });
    menu.addItem ("Delete", [this, band] { removeBand (band); });
    menu.showMenuAsync (menuAtPointer().withDeletionCheck (*this).withMinimumWidth (150).withStandardItemHeight (24));
}

Hint EqGraph::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (const int band = bandAt (p.toFloat()); band >= 0)
        return { "Band " + juce::String (band + 1) + ", " + frequencyText (bands[(std::size_t) band].hz),
                 { { "Drag", "Move" }, { "Shift", "Fine" }, { "Ctrl", "One direction" }, { "Wheel", "Q" }, { "Alt wheel", "Dynamic range" }, { "Alt press", "Listen" }, { "Double-click", "0 dB" } } };

    if (peakAt (p.toFloat()) >= 0) return { "Peak", { { "Drag", "Cut or boost it" } } };
    return { "Equalizer", { { "Double-click", "Add a band" }, { "Drag the curve", "Add a band" } } };
}
}
