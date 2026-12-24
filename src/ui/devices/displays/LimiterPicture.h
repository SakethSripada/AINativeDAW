#pragma once

#include "ui/devices/displays/DeviceDisplay.h"
#include <array>
#include <vector>

namespace daw::ui
{
/** The last seconds of a limiter: the peaks that come out, and above them what was cut off. The upper line is the
    ceiling; everything over the lower one is pushed against it, so moving that down makes the sound louder. */
class LimiterPicture final : public DeviceDisplay
{
public:
    explicit LimiterPicture (ShownDevice& d) : DeviceDisplay (d)        { keepLayers (0.10f); }

    void refresh() override;
    void resized() override;
    /** What the number says, in decibels. */
    float reduction() const                             { return held; }
    void setHasLabels (bool l)                          { if (std::exchange (hasLabels, l) != l) resized(); }

private:
    struct Point { float peak = quietest, reduction = 0.0f; };
    static constexpr float loudest = 12.0f, quietest = -36.0f, step = 2.0f;

    std::vector<Point> points;                          // a ring with the oldest at `next`
    std::size_t next = 0;
    int quietColumns = 1 << 20;                         // nothing to move out at first
    double lastTime = 0.0, sinceColumn = 0.0;
    float peak = quietest, reducedBy = 0.0f;            // of the column that is being filled
    static constexpr double columnTime = 1.0 / 60.0;
    float held = 0.0f;                                  // the reduction, which falls slowly enough to be read
    bool hasLabels = true;

    float placeOf (float db) const                      { return (loudest - db) / (loudest - quietest) * (float) getHeight(); }
    float yOf (float db) const                          { return juce::jlimit (0.0f, (float) getHeight(), placeOf (db)); }
    double levelAt (float y) const                      { return loudest - (double) y / getHeight() * (loudest - quietest); }

    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};

/** How loud the result is: now, over the whole song and in how wide a range, and its highest peak since playback began. */
class LoudnessPanel final : public DeviceDisplay
{
public:
    explicit LoudnessPanel (ShownDevice& d) : DeviceDisplay (d)         { keepLayers (0.06f); }
    void refresh() override;

private:
    static constexpr float quietest = -36.0f;
    enum Shown { shortTerm, integrated, range, peak };
    bool wasPlaying = false;

    /** How loud it was, four times a second for the last minute. Shown where a high panel has room for it. */
    std::vector<float> course = std::vector<float> (240, -100.0f);
    std::size_t nextInCourse = 0;
    double lastTaken = 0.0;
    juce::Rectangle<int> courseArea() const;
    void drawCourse (juce::Graphics&) const;
    std::array<float, 4> shown { -100.0f, -100.0f, 0.0f, -100.0f };

    bool isTall() const                                 { return getHeight() > 190; }
    void drawGround (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
