#pragma once

#include "dsp/devices/drum/DrumDevice.h"
#include "dsp/devices/kit/KitParameters.h"

namespace daw::dsp
{
/** A whole drum kit on one track: a drum synth on each of the usual keys. Only drums that sound cost anything. */
class KitDevice final : public Processor
{
public:
    KitDevice();

    std::string_view id() const override                        { return "kit"; }
    std::string_view name() const override                      { return "Drum Kit"; }
    bool isInstrument() const override                          { return true; }
    std::span<const ParameterInfo> parameters() const override  { return kit::parameterTable(); }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    double settleSeconds() const override                       { return 0; }
    double tailSeconds() const override                         { return tail.load (std::memory_order_relaxed); }

private:
    void handle (const NoteEvent&);
    void render (float* left, float* right, int numSamples);

    /** Hands an event to a drum at once. */
    static void send (DrumDevice&, NoteEvent);

    std::array<DrumDevice, kit::numPads> drums;
    std::array<int, kit::numPads> chokes {};
    LinearSmoother gain;
    std::atomic<double> tail { 0 };
};
}
