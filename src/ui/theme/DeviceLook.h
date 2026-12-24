#pragma once

#include "ui/theme/KnobCap.h"
#include <map>
#include <string_view>

namespace daw::ui
{
/** What a device's plate is made of, quiet enough that text on it stays easy to read. */
enum class Texture { plain, weight, wood, brushed, dusk, grille };

/** The face of a kind of device: one hue, one glyph and one material wherever it shows, from the chain to the
    mixer's slots. Relatives share a hue and differ in the glyph. */
struct DeviceLook
{
    juce::Colour accent;
    float tint = 0.0f;                  // how much of the accent is in the plate
    Cap cap = Cap::slate;
    Texture texture = Texture::plain;
    const char* glyph = nullptr;        // a path on a grid of 24 units, for drawGlyph

    /** By the id in the device catalog. A neutral look for a plugin and for a device that isn't known. */
    static const DeviceLook& of (std::string_view device);
    static const std::map<std::string_view, DeviceLook>& all();

    Shade plate() const;
    Shade header() const;
    Shade glass() const;
    /** Of what is chosen in the device's own character. Text on it is `ink`. */
    Shade face() const;
    juce::Colour heading() const;       // the title of a group of controls
    juce::Colour value() const          { return accent.withAlpha (0.30f); }        // a slider's field up to its value

    /** The plate's color at a place between its top (0) and its bottom (1). */
    juce::Colour plateAt (float fraction) const;
    /** For many places, with what plate() returns. */
    juce::Colour plateAt (const Shade&, float fraction) const;
};
}
