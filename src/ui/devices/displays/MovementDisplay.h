#pragma once

#include "dsp/devices/modulation/ModulationParameters.h"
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
    double shownTempo = 0.0;

    Type type() const                                   { return (Type) device.choice ("type"); }
    bool isCopies() const                               { return dsp::modulation::hasCopies (type()); }
    bool isNotches() const                              { return type() == Type::phaser || type() == Type::flanger; }

    dsp::modulation::Values allValues() const;
    double cyclesPerSecond() const;
    double longestDelay() const;                        // seconds from top to bottom
    double shapeAt (double cycles) const;
    float xOf (double hz) const;

    /** Where notches move around, in hertz, and how far to each side. */
    struct Sweep { double middle, octaves; };
    std::optional<Sweep> swept() const;

    std::vector<Handle> handles() const override;
    void valuesChanged() override;
    void draw (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void drawCopies (juce::Graphics&);
    void drawNotches (juce::Graphics&);
    void drawLevels (juce::Graphics&);
    void drawRotor (juce::Graphics&, bool isDrum) const;

    struct Rotor { juce::Point<float> center; float radius; };
    Rotor rotor (bool isDrum) const;
};
}
