#pragma once

#include "DeviceDisplay.h"
#include "SoundingNotes.h"

namespace daw::ui
{
/** The shape of an envelope, with a point at the end of each stage. Where the notes that sound are in it is marked. */
class EnvelopeEditor final : public DeviceDisplay
{
public:
    /** Parameter ids. Stages that the device doesn't have stay empty. */
    struct Ids { std::string delay, attack, hold, decay, sustain, release, attackCurve, decayCurve; };

    EnvelopeEditor (ShownDevice& d, Ids i) : DeviceDisplay (d), ids (std::move (i)) { keepLayers(); }

    void refresh() override;
    /** One for each note that sounds and hasn't come to its end. */
    const std::vector<juce::Point<float>>& marks() const    { return places; }

private:
    const Ids ids;
    SoundingNotes notes { 20.0 };
    std::vector<juce::Point<float>> places;

    /** Each stage is as wide as its knob is far round, so a short attack can still be seen. */
    struct Shape { float start, attack, hold, decay, release, sustainY; };
    Shape shape() const;

    float top() const                       { return hasTitle() ? 34.0f : 10.0f; }
    float bottom() const                    { return (float) getHeight() - 6.0f; }
    int numStages() const;
    float stageWidth() const                { return ((float) getWidth() - 16.0f) / ((float) numStages() + (ids.sustain.empty() ? 0.0f : 0.35f)); }
    float widthOf (const std::string& id) const;
    Axis axisFor (const std::string& id, float from) const;

    std::vector<Handle> handles() const override;
    double attackBend() const;
    double fallBend() const;
    std::optional<juce::Point<float>> placeOf (const SoundingNotes::Note&) const;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
