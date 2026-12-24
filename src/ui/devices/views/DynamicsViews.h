#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/WaveHistory.h"

/** The devices that work on single hits, pauses and peaks: gate, transient shaper, de-esser and clipper. */
namespace daw::ui
{
/** What a gate or an expander lets out for what goes in, with a dot where the sound is now. */
class GateCurve final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

    void refresh() override;

private:
    static constexpr float quietest = -80.0f;
    float shownInput = quietest;

    float xOf (float db) const              { return (1.0f - db / quietest) * (float) getWidth(); }
    float yOf (float db) const              { return juce::jlimit (0.0f, (float) getHeight(), db / quietest * (float) getHeight()); }
    float outputFor (float input) const;    // of a sound that gets louder

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class GateView final : public DeviceView
{
public:
    explicit GateView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 760; }
    void refresh() override;
    void resized() override;

private:
    GateCurve curve { device };
    WaveHistory waves { device, { "Reduction", 48.0f } };
    SidechainChoice sidechain { device };
};

class TransientView final : public DeviceView
{
public:
    explicit TransientView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 520; }
    void refresh() override;
    void resized() override;

private:
    WaveHistory waves { device, { "Change", 18.0f, true } };
};

/** From the top how much is taken away at each frequency, now and at most, and from below how
    much of the sound is hiss, with the threshold that it has to pass. */
class DeesserCurve final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

    void refresh() override;

private:
    static constexpr float deepest = -26.0f;
    float shownShare = -60.0f, shownReduction = 0.0f;

    float xOf (double hz) const;
    float yOf (float db) const              { return juce::jlimit (0.0f, (float) getHeight(), 6.0f + db / deepest * ((float) getHeight() - 6.0f)); }
    juce::Path pathFor (float reduction) const;

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class DeesserView final : public DeviceView
{
public:
    explicit DeesserView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 640; }
    void refresh() override;
    void resized() override;

private:
    DeesserCurve curve { device };
    WaveHistory waves { device, { "Reduction", 24.0f, false, 0 } };
};

/** The waves of a clipper, with its ceiling to drag. */
class ClipperWaves final : public WaveHistory
{
public:
    explicit ClipperWaves (ShownDevice& d) : WaveHistory (d, { "Removed", 24.0f }) {}

private:
    bool isMatched() const                  { return device.isOn ("levelMatch"); }
    float outputGain() const                { return juce::Decibels::decibelsToGain (value ("output")); }
    float inputGain() const override        { return outputGain() * (isMatched() ? 1.0f : juce::Decibels::decibelsToGain (value ("input"))); }
    float ceilingHeight() const;            // from the middle, as it comes out

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class ClipperView final : public DeviceView
{
public:
    explicit ClipperView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 560; }
    void refresh() override;
    void resized() override;

private:
    ClipperWaves waves { device };
};
}
