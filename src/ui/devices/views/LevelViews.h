#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"

/** The devices that mostly set levels: saturator and utility. */
namespace daw::ui
{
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

    int idealWidth() const override         { return 608; }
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
