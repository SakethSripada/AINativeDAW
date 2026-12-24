#pragma once

#include "dsp/devices/delay/DelayParameters.h"
#include "notation/BarMap.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/LevelTrail.h"

namespace daw::ui
{
/** The echoes of a delay as balls along the beats of the song: the left ones above the middle and the right ones below,
    as large as they are loud, and joined in the order in which they sound. They darken as the high cut takes more from
    each, and blur with the diffusion. While it plays, a ball lights up when a sound arrives there. The first ones are
    dragged to other times, to note lengths while the delay follows the song, and the second one up and down for the
    feedback. */
class EchoHops final : public DeviceDisplay
{
public:
    explicit EchoHops (ShownDevice& d) : DeviceDisplay (d)             { keepLayers (0.16f); }

    void refresh() override;

    /** In the chain there is no room for words at the side and below. */
    void setHasLabels (bool l)                              { if (std::exchange (hasLabels, l) != l) resized(); }
    bool isLit() const                                      { return lit; }

    /** A place in the song, such as "2.3", that many quarter notes after the start of a bar. */
    static juce::String placeText (int quarters, const notation::Meter&);
    /** The note length that is nearest to a time. */
    static int nearestNote (double seconds, double tempo);

private:
    using Mode = dsp::delay::Mode;

    struct Ball { double seconds; float level; bool isRight; int round; juce::Point<float> at; };

    bool hasLabels = true, lit = false;
    double tempo = 120.0, now = 0.0, lastSound = -100.0;
    LevelTrail heard;
    std::vector<Ball> balls;                                // in the order in which they sound

    Mode mode() const                                       { return (Mode) device.choice ("mode"); }
    double secondsOf (bool isRight) const;
    double span() const;                                    // seconds across the drawing
    float left() const                                      { return hasLabels ? 66.0f : 24.0f; }
    float right() const                                     { return (float) getWidth() - 20.0f; }
    float xOf (double seconds) const                        { return left() + (float) (seconds / span()) * (right() - left()); }
    float middle() const                                    { return (float) getHeight() * 0.5f; }
    float yOf (bool isRight) const                          { return middle() + (float) getHeight() * (isRight ? 0.25f : -0.25f); }
    /** What the balls are measured by: the height, unless it is so high that neighbors would touch. */
    float measure() const                                   { return juce::jmin ((float) getHeight(), (float) getWidth() * 0.34f); }
    float radiusOf (float level) const                      { return measure() * 0.130f * std::sqrt (juce::jlimit (0.0f, 1.15f, level)); }
    juce::Colour colorOf (const Ball&) const;
    void build();

    std::vector<Handle> handles() const override;
    void valuesChanged() override                           { build(); }
    void drawBeats (juce::Graphics&) const;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
    void drawBall (juce::Graphics&, juce::Point<float> at, float radius, juce::Colour, float alpha) const;
};
}
