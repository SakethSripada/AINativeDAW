#pragma once

#include "dsp/delay/SincDelayLine.h"
#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/rotary/RotaryParameters.h"
#include "dsp/filter/BandLimiter.h"
#include "dsp/filter/DcBlocker.h"
#include "dsp/filter/LinkwitzRiley.h"
#include "dsp/filter/Shelf.h"
#include "dsp/nonlinear/Drive.h"

namespace daw::dsp
{
/** A speaker cabinet for organs: an amplifier, a horn that turns above and a drum that turns the other
    way below, and two microphones around them. What comes toward a microphone is higher, louder and
    brighter than what goes away from it. */
class RotaryDevice final : public Processor
{
public:
    RotaryDevice();

    std::string_view id() const override                        { return "rotary"; }
    std::string_view name() const override                      { return "Rotary Speaker"; }
    bool takesNotes() const override                            { return true; }
    std::span<const ParameterInfo> parameters() const override  { return rotary::table; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                         { return latency; }
    double tailSeconds() const override                         { return 0.1; }

    /** Where horn and drum point, in turns, how fast each turns, and which speed was chosen last. */
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;

private:
    static constexpr int latency = (int) SincDelayLine::minInterpolatedDelay;
    static constexpr std::size_t numPaths = 3;                  // to each microphone: straight, and by two walls

    struct Rotor
    {
        double turns = 0, speed = 0, share = 0;                 // speed in turns per second; share of the way to the goal in a sample
        SincDelayLine line;
        std::array<Shelf, 2> shade;
        std::array<std::array<double, 2>, 2 * numPaths> aim {}; // cosine and sine of the angle of each path
    };

    double goalFor (std::size_t rotor) const;
    void placeMicrophones (float width);
    void processSample (float& left, float& right);

    std::array<float, rotary::numParameters> values {};
    double sampleRate = 48000, darkening = 0;
    bool isWheelUp = false;

    EffectFrame frame;
    std::array<Rotor, 2> rotors;                                // horn, drum
    Drive tube;
    DcBlocker<double> blocker;
    LinkwitzRiley split;
    LinkwitzRiley::Coefficients splitShape;
    BandLimiter filter;
    LinearSmoother push, hornLevel, drumLevel, closeness, microphones, echoes;
    std::array<std::atomic<float>, 5> shown {};
};
}
