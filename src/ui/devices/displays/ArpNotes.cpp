#include "ArpNotes.h"
#include "dsp/control/TempoSync.h"
#include "model/MusicalKey.h"
#include "ui/theme/Surface.h"
#include <algorithm>
#include <cmath>

namespace daw::ui
{
ArpNotes::ArpNotes (ShownDevice& d) : DeviceDisplay (d)
{
    keepLayers (0.12f);
    addAndMakeVisible (steps);
}

double ArpNotes::stepsPerBeat (const ShownDevice& d, double tempo)
{
    return d.isOn ("free") ? (double) d.value ("speed") * 60.0 / tempo : 1.0 / dsp::noteLengthBeats (d.choice ("rate"));
}

void ArpNotes::resized()
{
    DeviceDisplay::resized();
    const int left = hasLabels ? 58 : 8, height = hasLabels ? juce::jlimit (40, 54, getHeight() / 5) : 46;
    steps.setBounds (left, getHeight() - height - 10, getWidth() - left - 8, height);
}

juce::Rectangle<float> ArpNotes::grid() const
{
    const auto below = steps.getBounds();
    return juce::Rectangle<int>::leftTopRightBottom (below.getX(), 12, below.getRight(), below.getY() - 8).toFloat();
}

/** A few rows stay as thick as a finger, in the middle. */
juce::Rectangle<float> ArpNotes::rowArea (int row) const
{
    const auto all = grid();
    const float height = juce::jmin (34.0f, all.getHeight() / (float) juce::jmax (1, (int) rows.size()));
    return { all.getX(), all.getCentreY() + height * ((float) rows.size() * 0.5f - (float) row - 1.0f), all.getWidth(), height };
}

juce::Rectangle<float> ArpNotes::boxOf (const NoteOut& n) const
{
    const auto row = rowArea ((int) (std::ranges::lower_bound (rows, juce::roundToInt (n.pitch)) - rows.begin()));
    const float perBeat = (float) stepsPerBeat (device, tempo()) * row.getWidth() / (float) steps.columns();
    const float left = row.getX() + n.start * perBeat, right = juce::jmin (row.getRight(), row.getX() + n.end * perBeat);
    return { left + 1.0f, row.getY() + 1.5f, juce::jmax (3.0f, right - left - 2.0f), juce::jmax (2.0f, row.getHeight() - 3.0f) };
}

void ArpNotes::work()
{
    const double beats = steps.columns() / stepsPerBeat (device, tempo());
    result = playThrough (device, { { 0, beats * 0.999, 60 }, { 0, beats * 0.999, 63 }, { 0, beats * 0.999, 67 } }, beats, tempo());
    rows.clear();
    for (auto& n : result) rows.push_back (juce::roundToInt (n.pitch));
    std::ranges::sort (rows);
    rows.erase (std::ranges::unique (rows).begin(), rows.end());
    if (rows.empty()) rows = { 60, 63, 67 };
}

/** The pattern can be shorter than what is shown, so the light goes on to where it comes again. */
void ArpNotes::followSounding()
{
    const int size = (int) steps.pattern().size(), now = steps.sounding();      // the device can still be at a step that has just been removed
    int column = -1;
    if (now >= 0 && now < size && device.workspace.transport.isPlaying())
    {
        column = litColumn;
        if (column < 0 || column % size != now)
        {
            column = juce::jmax (0, column);
            while (column % size != now) ++column;
            if (column >= steps.columns()) column = now;
        }
    }
    if (std::exchange (litColumn, column) != column) repaint();
}

void ArpNotes::refresh()
{
    steps.refresh();
    const auto now = device.workspace.scene.key() + " " + juce::String (tempo()) + " " + toJuce (steps.patternText());
    if (std::exchange (context, now) != now)
    {
        work();
        renewShape();
    }
    followSounding();
    DeviceDisplay::refresh();
}

void ArpNotes::drawShape (juce::Graphics& g)
{
    const int columns = steps.columns();
    for (int row = 0; row < (int) rows.size(); ++row)
    {
        const auto area = rowArea (row);
        if (hasLabels && area.getHeight() >= 11.0f)
        {
            g.setColour (color::text3);
            drawText (g, pitchName (rows[(std::size_t) row]), TextStyle::small, area.withX (0.0f).withWidth (area.getX() - 8.0f).toNearestInt(), juce::Justification::centredRight);
        }
        for (int i = 0; i < columns; ++i)
        {
            const float left = area.getX() + area.getWidth() * (float) i / (float) columns, right = area.getX() + area.getWidth() * (float) (i + 1) / (float) columns;
            fillRounded (g, juce::Rectangle<float>::leftTopRightBottom (left + 1.0f, area.getY() + 1.5f, right - 1.0f, area.getBottom() - 1.5f), juce::Colours::white.withAlpha (i / 4 % 2 != 0 ? 0.028f : 0.055f), size::radiusNote);
        }
    }

    const auto accent = device.color();
    for (auto& n : result)
    {
        const auto tint = accent.interpolatedWith (juce::Colours::black, 0.38f).interpolatedWith (accent.interpolatedWith (juce::Colours::white, 0.10f), juce::jlimit (0.0f, 1.0f, n.velocity));
        const auto box = boxOf (n);
        g.setGradientFill (juce::ColourGradient::vertical (tint.interpolatedWith (juce::Colours::white, 0.14f), box.getY(), tint, box.getBottom()));
        g.fillRoundedRectangle (box, juce::jmin (3.5f, box.getHeight() * 0.4f));
    }

    if (! hasLabels) return;
    g.setColour (color::text3);
    drawText (g, "Velocity", TextStyle::small, steps.getBounds().withX (0).withWidth (steps.getX() - 8), juce::Justification::centredRight);
}

void ArpNotes::draw (juce::Graphics& g)
{
    if (litColumn < 0) return;
    const auto all = grid();
    const float width = all.getWidth() / (float) steps.columns(), left = all.getX() + width * (float) litColumn;
    const auto accent = device.color();
    fillRounded (g, { left, all.getY() - 4.0f, width, (float) getHeight() - all.getY() - 4.0f }, accent.withAlpha (0.15f), size::radiusNote);

    // What began earlier and is held shines too.
    for (auto& n : result)
    {
        const auto box = boxOf (n);
        if (box.getX() > left + width - 2.0f || box.getRight() < left + 2.0f) continue;
        fillRounded (g, box.expanded (3.0f), accent.withAlpha (0.28f), size::radiusGroup);
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white, box.getY(), accent.interpolatedWith (juce::Colours::white, 0.45f), box.getBottom()));
        g.fillRoundedRectangle (box, juce::jmin (3.5f, box.getHeight() * 0.4f));
    }
}
}
