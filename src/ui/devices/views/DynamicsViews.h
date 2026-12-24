#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/WaveHistory.h"

/** The devices that work on single hits and pauses: gate and transient shaper. */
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
}
