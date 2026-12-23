#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/LevelHistory.h"

/** The devices that mostly set levels: limiter, saturator and utility. */
namespace daw::ui
{
/** What comes out for what goes in: the gain lifts it, and the ceiling cuts it off. */
class LimiterCurve final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

private:
    static constexpr float quietest = -36.0f, loudest = 6.0f;

    float xOf (float db) const              { return (db - quietest) / (loudest - quietest) * (float) getWidth(); }
    float yOf (float db) const              { return (loudest - db) / (loudest - quietest) * (float) getHeight(); }

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class LimiterView final : public DeviceView
{
public:
    explicit LimiterView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 700; }
    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    LimiterCurve curve { device };
    LevelHistory history { device, { 0, 1, 12.0f } };
    juce::Rectangle<int> readout;
    std::array<juce::String, 4> shown;      // loudness and true peak, as text
};

/** What the saturator makes of a wave that rises from full negative to full positive. */
class SaturatorCurve final : public DeviceDisplay
{
public:
    explicit SaturatorCurve (ShownDevice&);

private:
    static constexpr int points = 120;      // half a cycle of 200 Hz at 48 kHz

    static constexpr float tallest = 1.35f; // uneven curves go past full scale on one side

    std::unique_ptr<dsp::Processor> spare;
    std::array<float, points> output {};

    std::vector<Handle> handles() const override;
    void valuesChanged() override;
    void draw (juce::Graphics&) override;
};

class SaturatorView final : public DeviceView
{
public:
    explicit SaturatorView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 600; }
    void refresh() override;
    void resized() override;

private:
    SaturatorCurve curve { device };
};

/** Where the sound sits between the speakers. */
class StereoField final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

private:
    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class UtilityView final : public DeviceView
{
public:
    explicit UtilityView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 420; }
    void refresh() override;
    void resized() override;

private:
    StereoField field { device };
};
}
