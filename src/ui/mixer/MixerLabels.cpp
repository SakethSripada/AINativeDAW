#include "MixerLabels.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
int MixerLabels::rowAt (juce::Point<int> p) const
{
    const auto l = layout();
    if (p.y >= l.pan.getY() && p.y < l.pan.getBottom()) return pan;
    if (p.y < l.sends.getY() || p.y >= l.sends.getBottom()) return nothing;
    const int row = group.firstSend() + (p.y - l.sends.getY()) / StripLayout::sendStep;
    return row < (int) workspace.scene.receivers().size() ? row : nothing;
}

void MixerLabels::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    const auto l = layout();
    const auto label = [&] (const char* text, juce::Rectangle<int> row, juce::Colour c = color::text3)
    {
        g.setColour (c);
        if (! row.isEmpty()) drawText (g, text, TextStyle::small, row.withX (size::inset).withWidth (getWidth() - size::inset - 2));
    };

    const bool hasBoth = group.choices().width == StripWidth::wide;
    label ("Inserts", l.addSlot);
    label ("Sends", l.addSend);
    label (hasBoth ? "Pan, width" : group.choices().turnsWidth ? "Width" : "Pan", l.pan, hovered == pan && ! hasBoth ? color::text : color::text3);
    label (group.sendOnFaders() != 0 ? "Send level" : group.rows().isPeakBelow ? "Level" : "Level, peak", l.level);
    if (group.rows().isPeakBelow) label ("Peak", l.peak);
    label ("Output", l.output);

    const auto& receivers = workspace.scene.receivers();

    for (int row = 0; row < l.visibleSends; ++row)
    {
        const int index = group.firstSend() + row;
        if (index >= (int) receivers.size()) break;
        const auto* t = workspace.scene.track (receivers[(std::size_t) index]);
        if (t == nullptr) continue;

        const auto box = l.send (row).withX (size::inset - 4).withRight (getWidth() - 2);
        const bool isOnFaders = group.sendOnFaders() == t->number;
        if (isOnFaders)             drawRaised (g, box.toFloat(), shade::of (t->color), size::radiusItem);
        else if (hovered == index)  fillRounded (g, box.toFloat(), color::controlHover, size::radiusItem);

        const auto letter = index < 26 ? juce::String::charToString ((juce::juce_wchar) ('A' + index)) : juce::String (index + 1);
        g.setColour (isOnFaders ? color::ink : t->color);
        drawText (g, letter, TextStyle::smallStrong, box.withTrimmedLeft (4));
        g.setColour (isOnFaders ? color::ink : hovered == index ? color::text : color::text2);
        drawText (g, t->name, TextStyle::small, box.withTrimmedLeft (15).withTrimmedRight (2));
    }

    // Narrow strips have no room for the numbers of their scale.
    if (group.choices().width != StripWidth::narrow) return;
    g.setColour (color::text3);
    for (int db : l.marks())
        if (db % 6 == 0)
            drawText (g, db > 0 ? "+" + juce::String (db) : juce::String (std::abs (db)), TextStyle::small, juce::Rectangle<int> (getWidth() - 32, juce::roundToInt (l.yOf (db)) - 7, 26, 14), juce::Justification::centredRight);
}

void MixerLabels::mouseDown (const juce::MouseEvent& e)
{
    const int row = rowAt (e.getPosition());
    if (row == pan && onTurnsWidth) onTurnsWidth();
    if (row < 0) return;
    const int receiver = workspace.scene.receivers()[(std::size_t) row];
    group.setSendOnFaders (group.sendOnFaders() == receiver ? 0 : receiver);
}

void MixerLabels::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (rowAt (e.getPosition()) >= 0 && wheel.deltaY != 0.0f) group.scrollSends (wheel.deltaY > 0 ? -1 : 1);
    else juce::Component::mouseWheelMove (e, wheel);
}

Hint MixerLabels::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int row = rowAt (p);
    if (row == pan && group.choices().width != StripWidth::wide) return { group.choices().turnsWidth ? "Stereo width" : "Pan", { { "Click", group.choices().turnsWidth ? "Show the pan" : "Show the stereo width" } } };
    if (row < 0) return {};
    const auto* t = workspace.scene.track (workspace.scene.receivers()[(std::size_t) row]);
    if (t == nullptr) return {};
    return { "All sends to " + t->name, { { "Click", group.sendOnFaders() == t->number ? "Show the levels again" : "Set them with the faders" } } };
}
}
