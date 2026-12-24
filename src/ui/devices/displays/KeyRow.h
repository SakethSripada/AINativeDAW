#pragma once

#include "ui/theme/Surface.h"
#include <optional>

namespace daw::ui
{
/** Piano keys side by side, for instruments that are played from their drawing. */
struct KeyRow
{
    int first = 36, last = 71;                      // both are white keys
    juce::Rectangle<float> area;

    bool contains (int key) const                   { return key >= first && key <= last; }
    juce::Rectangle<float> areaOf (int key) const;
    std::optional<int> keyAt (juce::Point<float>) const;

    void draw (juce::Graphics&) const;
    /** Over the drawn row: one key that is down, in a color. */
    void drawPressed (juce::Graphics&, int key, juce::Colour) const;

    static bool isBlack (int key)                   { return juce::MidiMessage::isMidiNoteBlack (key); }

private:
    static int whitesBefore (int key);
    void drawName (juce::Graphics&, int key) const;
    float whiteWidth() const                        { return area.getWidth() / (float) (whitesBefore (last) - whitesBefore (first) + 1); }
};
}
