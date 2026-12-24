#pragma once

#include "dsp/devices/reverb/ReverbParameters.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/LevelTrail.h"

namespace daw::ui
{
/** The space of a reverb, seen from inside. Sound goes away from the eye, so what lies farther back is heard later, and
    the walls fade there as the sound does. The walls stand where the size has them, there are as many as the echoes are
    dense, and the first echoes are points of light on them. Shimmer rises from the depth. While it plays, each sound
    runs through the space as light. */
class ReverbSpace final : public DeviceDisplay
{
public:
    explicit ReverbSpace (ShownDevice& d) : DeviceDisplay (d)          { keepLayers (0.0f); }

    void refresh() override;

    /** A small one has no marks of time. */
    void setHasLabels (bool l)                              { if (std::exchange (hasLabels, l) != l) resized(); }
    bool isLit() const                                      { return lit; }
    /** Until the last of it is 60 dB down: the highs, middles or lows, or the shimmer, whichever stays longest. */
    static double secondsUntilSilent (const ShownDevice&, double tempo);

private:
    using Mode = dsp::reverb::Mode;

    struct Wall { double seconds; float strength; juce::Path outline, light; };         // the light is its line as a shape to fill

    bool hasLabels = true, lit = false;
    double tempo = 120.0, now = 0.0, lastSound = -100.0, risen = 0.0, silentAfter = 2.0;
    LevelTrail heard;
    std::vector<Wall> walls;                                // from the eye into the depth

    Mode mode() const                                       { return (Mode) device.choice ("mode"); }
    juce::Point<float> eye() const                          { return { (float) getWidth() * 0.5f, (float) getHeight() * 0.5f }; }
    /** Half the width and height of the space where the eye is. */
    juce::Point<float> reach() const;
    /** How large something looks that is reached after a time, against how it looks near by. */
    double nearness (double seconds) const                  { return 1.0 / (1.0 + depth * seconds); }
    /** How deep a second is. Less in a space that rings for long, so that its end can still be seen and taken. */
    double depth = 1.8;
    static constexpr float floorAt = 0.62f;                 // of the reach below the eye
    double predelay() const;
    bool hasFloor() const                                   { return mode() == Mode::room || mode() == Mode::hall; }
    juce::Path outline (double seconds) const;
    juce::Colour colorAt (double seconds) const;
    void build();
    void drawShimmer (juce::Graphics&) const;

    std::vector<Handle> handles() const override;
    void valuesChanged() override                           { build(); }
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
