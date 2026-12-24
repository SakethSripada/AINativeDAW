#pragma once

#include "dsp/devices/modulation/ModulationParameters.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/MeasuredResponse.h"

namespace daw::ui
{
/** What the chosen type does: how late its copies come, which tones it takes out, how loud it is
    over time, or where the speakers of a cabinet point. */
class MovementDisplay final : public DeviceDisplay
{
public:
    explicit MovementDisplay (ShownDevice&);

    void refresh() override;

private:
    using Type = dsp::modulation::Type;

    std::unique_ptr<dsp::Processor> spare;              // set like the device, but standing still
    MeasuredResponse response;
    juce::Path line;
    float position = 0.0f, drum = 0.0f;                 // from the device while it plays

    Type type() const                                   { return (Type) device.choice ("type"); }
    bool isCopies() const                               { return dsp::modulation::hasCopies (type()); }
    bool isNotches() const                              { return type() == Type::phaser || type() == Type::flanger; }

    dsp::modulation::Values allValues() const;
    double cyclesPerSecond() const;
    double longestDelay() const;                        // seconds from top to bottom
    double shapeAt (double cycles) const;

    std::vector<Handle> handles() const override;
    void valuesChanged() override;
    void draw (juce::Graphics&) override;
    void drawCopies (juce::Graphics&);
    void drawNotches (juce::Graphics&);
    void drawLevels (juce::Graphics&);
    void drawSpeakers (juce::Graphics&);
};

/** Shows only the controls that the chosen type uses. */
class ModulationView final : public DeviceView
{
public:
    explicit ModulationView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 690; }
    void refresh() override;
    void resized() override;

private:
    MovementDisplay display { device };
    int arranged = -1;                                  // the type and switches that the controls stand for

    int arrangement() const;
    bool uses (std::string_view id) const;
};
}
