#pragma once

#include "dsp/devices/tune/TuneDevice.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/TapReader.h"

namespace daw::ui
{
/** The last seconds of the melody: gray as it was sung, and in color as it comes out, over rows for the notes of the
    key, with a piano before them. The rows follow the singer. A press on a key leaves its note out or uses it. */
class PitchTrace final : public DeviceDisplay
{
public:
    explicit PitchTrace (ShownDevice&);

    void refresh() override;
    void resized() override;

    /** Adds a moment, in semitones and below zero where there is no pitch. */
    void add (float sung, float corrected);
    /** Where a pitch lies, for tests. */
    int rowOf (float pitch) const                       { return juce::roundToInt (yOf (pitch)); }

private:
    struct Column { float sung = -1, corrected = -1; };
    static constexpr float seconds = 4.0f, columnWidth = 2.0f, rows = 14.0f;
    static constexpr int keyWidth = 46;

    TapReader melody;
    std::vector<Column> columns;                        // a ring with the oldest at `next`
    std::size_t next = 0;
    int numInColumn = 0, quietColumns = 1 << 20;
    float middle = 60.0f;                               // the note half way up

    int notes = 0;                                      // that it is drawn to, a bit for each

    int targets() const;
    void press (const juce::MouseEvent&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
    float yOf (float pitch) const                       { return (float) getHeight() * (0.5f - (pitch - middle) / rows); }
};

/** The twelve notes as keys to switch. Those outside the key are dark. */
class NoteKeys final : public juce::Component, public HintSource
{
public:
    explicit NoteKeys (ShownDevice& d) : device (d)     {}

    void refresh();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override { hover (noteAt (e.x)); }
    void mouseExit (const juce::MouseEvent&) override   { hover (-1); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    ShownDevice& device;
    int allowed = 0, inKey = 0, hovered = -1;           // a bit for each note

    int noteAt (int x) const                            { return juce::jlimit (0, 11, x * 12 / juce::jmax (1, getWidth())); }
    void hover (int note)                               { if (std::exchange (hovered, note) != note) repaint(); }
};

/** Bit n is the note n semitones above C, for a device with the settings of a key. */
int notesOfKey (const ShownDevice&);
}
