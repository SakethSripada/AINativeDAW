#pragma once

#include "dsp/devices/tune/TuneDevice.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** The last seconds of the melody: grey as it was sung, and in colour as it comes out, over rows
    for the notes of the key. The rows follow the singer. */
class PitchTrace final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;
    ~PitchTrace() override                              { connect (false); }

    void refresh() override;
    void resized() override;

    /** Adds a moment, in semitones and below zero where there is no pitch. */
    void add (float sung, float corrected);

private:
    struct Column { float sung = -1, corrected = -1; };
    static constexpr float seconds = 4.0f, columnWidth = 2.0f, rows = 14.0f;

    dsp::AudioTap* tap = nullptr;
    std::vector<Column> columns;                        // a ring with the oldest at `next`
    std::size_t next = 0;
    int numInColumn = 0, quietColumns = 1 << 20;
    float middle = 60.0f;                               // the note half way up

    void connect (bool shouldListen);
    void draw (juce::Graphics&) override;
    float yOf (float pitch) const                       { return (float) getHeight() * (0.5f - (pitch - middle) / rows); }
};

/** The twelve notes as keys to switch. Those outside the key are dark. */
class NoteKeys final : public juce::Component, public HintSource
{
public:
    explicit NoteKeys (ShownDevice& d) : device (d)     { setOpaque (true); }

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

class TuneView final : public DeviceView
{
public:
    explicit TuneView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override                     { return 760; }
    void refresh() override;
    void resized() override;

private:
    PitchTrace trace { device };
    NoteKeys keys { device };
};

/** Bit n is the note n semitones above C, for a device with the settings of a key. */
int notesOfKey (const ShownDevice&);
}
