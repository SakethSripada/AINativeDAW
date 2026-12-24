#pragma once

#include "ui/theme/Theme.h"

namespace daw::ui
{
enum class Icon
{
    none, skipBack, play, stop, record, loop, undo, redo, search, chevronDown, chevronRight, chevronLeft, folder, waveform, piano, drum, mic,
    pencil, pointer, scissors, mute, plus, cross, copy, maximize, minimize, panelBottom, panelLeft, panelRight, magnet, music, bin, zoomIn, zoomOut,
    link, check, settings, power, headphones, ellipsis, openWindow, package, cable, keyboard,
    steps, notes, mixer, devices, arrange, metronome, automation, brush        // drawn for this application
};

/** Draws an icon as strokes, or filled for transport symbols. Outlines are kept for each size. */
void drawIcon (juce::Graphics&, Icon, juce::Rectangle<float> area, float size, bool filled = false);

/** For menus, which take a Drawable. */
std::unique_ptr<juce::Drawable> iconDrawable (Icon, juce::Colour);
}
