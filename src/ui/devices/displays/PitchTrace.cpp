#include "PitchTrace.h"
#include "devices/SongKey.h"
#include "model/MusicalKey.h"
#include "ui/devices/displays/Ring.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
using dsp::TuneDevice;

namespace
{
constexpr const char* noteIds[] { "noteC", "noteCs", "noteD", "noteDs", "noteE", "noteF", "noteFs", "noteG", "noteGs", "noteA", "noteAs", "noteB" };

bool isBlack (int note)                 { return ((0b010101001010 >> ((note + 1200) % 12)) & 1) != 0; }
juce::String nameOf (int note)          { return pitchName (note).retainCharacters (juce::String::fromUTF8 ("ABCDEFG#b\xe2\x99\xaf\xe2\x99\xad")); }
}

int notesOfKey (const ShownDevice& device)
{
    dsp::Transport song;
    if (auto* plugin = device.builtIn()) devices::setKey (song, plugin->edit);
    const auto key = dsp::keysetting::keyFor (song, device.isOn ("follow"), device.choice ("root"), device.choice ("scale"));

    int notes = 0;
    for (int n = 0; n < 12; ++n) if (key.scale.contains (n, key.root)) notes |= 1 << n;
    return notes;
}

//==============================================================================
PitchTrace::PitchTrace (ShownDevice& d)
    : DeviceDisplay (d), melody ([&d] { auto* tune = d.processor<TuneDevice>(); return tune != nullptr ? &tune->pitchTrace() : nullptr; })
{
    keepLayers (0.08f);
}

int PitchTrace::targets() const
{
    int now = notesOfKey (device);
    for (int n = 0; n < 12; ++n) if (! device.isOn (noteIds[n])) now &= ~(1 << n);
    return now;
}

void PitchTrace::resized()
{
    DeviceDisplay::resized();
    keepNewest (columns, next, (std::size_t) juce::jmax (1, juce::roundToInt ((float) (getWidth() - keyWidth) / columnWidth)));
    numInColumn = 0;
}

void PitchTrace::add (float sung, float corrected)
{
    if (columns.empty()) return;
    const auto* tune = device.processor<TuneDevice>();
    const double rate = tune != nullptr ? tune->traceRate() : 250.0;
    const int perColumn = juce::jmax (1, juce::roundToInt (rate * seconds / (double) columns.size()));
    auto& column = columns[next];
    if (numInColumn == 0) column = {};
    if (sung >= 0.0f) column = { sung, corrected };
    if (++numInColumn < perColumn) return;

    numInColumn = 0;
    quietColumns = column.sung < 0.0f ? quietColumns + 1 : 0;
    next = (next + 1) % columns.size();

    // The rows stay where they are until the melody comes close to the edge.
    if (sung >= 0.0f)
    {
        const float distance = sung - middle, room = rows * 0.5f - 2.0f, before = middle;
        if (std::abs (distance) > rows) middle = std::round (sung);
        else if (std::abs (distance) > room) middle += (distance - std::copysign (room, distance)) * 0.2f;
        if (middle != before) renewShape();
    }
}

void PitchTrace::refresh()
{
    bool hasNew = false;
    for (auto& frame : melody.take())
    {
        add (frame.left, frame.right);
        hasNew = hasNew || quietColumns <= (int) columns.size();
    }

    if (const int now = targets(); std::exchange (notes, now) != now) renewShape();
    if (hasNew) repaint();
    DeviceDisplay::refresh();
}

void PitchTrace::press (const juce::MouseEvent& e)
{
    if (e.position.x >= (float) keyWidth || e.mods.isPopupMenu()) return;
    const int note = (juce::roundToInt (middle + (0.5f - e.position.y / (float) getHeight()) * rows) + 1200) % 12;
    if ((notesOfKey (device) >> note & 1) != 0) device.set (noteIds[note], device.isOn (noteIds[note]) ? 0.0 : 1.0);
}

void PitchTrace::drawShape (juce::Graphics& g)
{
    const PixelGrid grid (g);
    const float width = (float) getWidth(), rowHeight = (float) getHeight() / rows, keys = (float) keyWidth;
    const int inKey = notesOfKey (device), used = targets();

    for (int note = (int) std::floor (middle - rows * 0.5f); note <= (int) std::ceil (middle + rows * 0.5f); ++note)
    {
        const int n = (note + 1200) % 12;
        const bool isTarget = (used >> n & 1) != 0, isDark = isBlack (n);
        const auto row = juce::Rectangle<float> (0.0f, yOf ((float) note) - 0.5f * rowHeight, width, rowHeight);

        // Lanes for the notes that it is drawn to, with a line where each is in tune.
        if (isTarget)
        {
            g.setColour (device.color().withAlpha (0.085f));
            g.fillRect (row.withTrimmedLeft (keys).reduced (0.0f, 0.5f));
            g.setColour (device.color().withAlpha (0.30f));
            g.fillRect (grid.across (keys, row.getCentreY(), width - keys));
        }

        const auto key = row.withWidth (isDark ? keys * 0.66f : keys - 2.0f).reduced (0.0f, 0.5f);
        const auto body = isDark ? juce::Colour (0xff4a4c51) : juce::Colour (0xffd8d4ca);
        fillRounded (g, key.withTrimmedLeft (-4.0f), (inKey >> n & 1) == 0 ? body.withMultipliedAlpha (isDark ? 0.8f : 0.28f) : body, size::radiusNote, rightCorners);
        if (isTarget) fillRounded (g, key.withLeft (key.getRight() - 5.0f), device.color(), size::radiusNote, rightCorners);
        if (isDark || rowHeight < 11.0f || row.getY() < 0.0f || row.getBottom() > (float) getHeight()) continue;       // no name is cut in half
        g.setColour ((inKey >> n & 1) == 0 ? color::text3 : color::ink);
        drawText (g, pitchName (note), TextStyle::tiny, key.withTrimmedLeft (5.0f).toNearestInt());
    }
}

void PitchTrace::draw (juce::Graphics& g)
{
    const auto trace = getLocalBounds().withTrimmedLeft (keyWidth);
    if (quietColumns > (int) columns.size())
    {
        g.setColour (color::text2);
        drawText (g, "Play a voice to see its melody", TextStyle::body, trace, juce::Justification::centred);
        return;
    }

    const auto line = [&] (float Column::* pitch)
    {
        juce::Path path;
        float before = -1.0f;
        for (std::size_t i = 0; i < columns.size(); ++i)
        {
            const float now = columns[(next + i) % columns.size()].*pitch, x = (float) keyWidth + (float) i * columnWidth;
            if (now >= 0.0f)
            {
                if (before < 0.0f) path.startNewSubPath (x, yOf (now)); else path.lineTo (x, yOf (now));
            }
            before = now;
        }
        return path;
    };

    g.setColour (juce::Colours::white.withAlpha (0.50f));
    g.strokePath (line (&Column::sung), juce::PathStrokeType (1.3f));
    const auto corrected = line (&Column::corrected);
    g.setColour (device.color().withAlpha (0.22f));
    g.strokePath (corrected, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (device.color());
    g.strokePath (corrected, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    auto words = trace.reduced (10, 5).removeFromTop (14);
    g.setColour (juce::Colours::white.withAlpha (0.65f));
    drawText (g, "Sung", TextStyle::small, words.removeFromLeft (34));
    g.setColour (device.color());
    drawText (g, "Corrected", TextStyle::small, words);
}

//==============================================================================
void NoteKeys::refresh()
{
    int now = 0;
    for (int n = 0; n < 12; ++n) if (device.isOn (noteIds[n])) now |= 1 << n;
    const int key = notesOfKey (device);
    if (std::exchange (allowed, now) != now || std::exchange (inKey, key) != key) repaint();
}

void NoteKeys::paint (juce::Graphics& g)
{
    drawSunk (g, getLocalBounds().toFloat(), size::radiusControl);

    for (int n = 0; n < 12; ++n)
    {
        const auto cell = juce::Rectangle<int>::leftTopRightBottom (n * getWidth() / 12, 0, (n + 1) * getWidth() / 12, getHeight()).reduced (1, 2);
        const bool isInKey = (inKey >> n & 1) != 0, isOn = isInKey && (allowed >> n & 1) != 0;
        if (isOn) fillRounded (g, cell.toFloat(), device.color(), size::radiusNote);
        else if (hovered == n && isInKey) fillRounded (g, cell.toFloat(), color::wellHover, size::radiusNote);
        g.setColour (isOn ? color::ink : isInKey ? color::text2 : color::textOff);
        drawText (g, nameOf (n), isBlack (n) ? TextStyle::small : TextStyle::strong, cell, juce::Justification::centred);
    }
}

void NoteKeys::mouseDown (const juce::MouseEvent& e)
{
    const int note = noteAt (e.x);
    if (! e.mods.isLeftButtonDown() || (inKey >> note & 1) == 0) return;
    device.set (noteIds[note], (allowed >> note & 1) != 0 ? 0.0 : 1.0);
}

Hint NoteKeys::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int note = noteAt (p.x);
    if ((inKey >> note & 1) == 0) return { nameOf (note) + ", not in the key", {} };
    return { nameOf (note), { { "Click", (allowed >> note & 1) != 0 ? "leave out" : "use" } } };
}
}
