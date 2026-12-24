#pragma once

#include "dsp/devices/bass808/Bass808.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/SoundingNotes.h"

namespace daw::ui
{
/** One note of the 808 from strike to silence, played by a spare copy of it, and the fall of its pitch as a line over it.
    The start takes far more room than the end, since that is where most of it happens. A click plays the note. */
class BassHit final : public DeviceDisplay
{
public:
    explicit BassHit (ShownDevice&);

    void refresh() override;
    void mouseUp (const juce::MouseEvent&) override;

    float xOf (double seconds) const;
    double timeAt (float x) const;

private:
    static constexpr int drawnKey = 29;                 // F1, in the middle of where basses play
    static constexpr float inset = 14.0f;

    std::unique_ptr<dsp::Processor> spare = dsp::Bass808Device::create();
    struct Column { float low = 0.0f, high = 0.0f, around = 0.0f; };       // the last is the peak of the cycles near it
    std::vector<Column> columns;                        // two for each pixel
    double span = 2.0;                                  // seconds across the drawing
    SoundingNotes notes { 40.0 };
    PlayingByMouse player { device };

    /** What a frame shows of the last note. */
    struct Now { int key = drawnKey; float x = -1.0f; double hertz = 0.0; bool operator== (const Now&) const = default; };
    Now now;

    double length() const                   { return 0.001 * (value ("hold") + value ("decay")); }
    float highest() const                   { return juce::jmax (24.0f, value ("punch") + value ("drop")); }
    float bottom() const                    { return (float) getHeight() * 0.80f; }
    float yOf (float semitones) const       { return bottom() - semitones / highest() * (float) getHeight() * 0.66f; }
    float semitonesAt (double seconds) const;
    double pitchOf (int key) const          { return key + value ("transpose") + value ("tune") * 0.01; }
    Now movement() const;
    juce::Rectangle<int> readoutArea() const { return { getWidth() - 134, 6, 122, 44 }; }

    void valuesChanged() override;
    std::vector<Handle> handles() const override;
    void press (const juce::MouseEvent&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
