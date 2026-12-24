#pragma once

#include "ui/theme/DeviceLook.h"
#include "ui/theme/Surface.h"

/** The surfaces of a device: a plate in a trace of its hue, and displays of dark glass set into it. */
namespace daw::ui
{
/** Fills an area with the plate and its texture. Only what has to be painted costs anything, so controls on the
    plate don't need to know its color. The area has to be the same for all parts of a plate that are painted. */
void drawPlate (juce::Graphics&, juce::Rectangle<int> whole, const DeviceLook&);

/** The ground of a display: nearly black, lit from below, with a dark rim on top and a light lip at the bottom.
    `glow` is how bright the light is. Paint on it, then call finishGlass. */
void drawGlass (juce::Graphics&, juce::Rectangle<int> area, const DeviceLook&, float glow = 0.15f);

/** Covers the corners with what is behind the glass, above and below, and mends the rim. */
void finishGlass (juce::Graphics&, juce::Rectangle<int> area, juce::Colour above, juce::Colour below);

/** The sign of a device: its glyph in ink on its hue, gray while it is off. */
void drawEmblem (juce::Graphics&, juce::Rectangle<float> area, const DeviceLook&, bool isOn);

/** A component that others stand on, so that they can round their corners toward its color. */
struct Ground
{
    virtual ~Ground() = default;
    virtual juce::Colour colorAt (int y) const = 0;     // in its own coordinates
    /** For one that has fields of another color on it. */
    virtual juce::Colour colorUnder (juce::Point<int> p) const  { return colorAt (p.y); }
};

/** The color behind a component at one of its rows; that of a sheet if no parent is a Ground. */
juce::Colour colorBehind (const juce::Component&, int y);
}
