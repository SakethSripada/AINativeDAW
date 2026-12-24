#pragma once

#include "dsp/devices/epiano/EpianoVoice.h"
#include "dsp/filter/DcBlocker.h"
#include "dsp/filter/Shelf.h"
#include "dsp/nonlinear/Drive.h"
#include "dsp/struck/FollowedSettings.h"
#include <atomic>

namespace daw::dsp
{
/** An electric piano, modeled from the hammer to the amplifier. */
class EpianoDevice final : public Processor
{
public:
    EpianoDevice();

    std::string_view id() const override                        { return "epiano"; }
    std::string_view name() const override                      { return "Electric Piano"; }
    bool isInstrument() const override                          { return true; }
    std::span<const ParameterInfo> parameters() const override  { return epiano::parameterTable; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                         { return voices.latencySamples(); }
    double tailSeconds() const override                         { return tail.load (std::memory_order_relaxed); }

private:
    void tick();
    void amplify (struck::Piece&, int samples);

    struck::KeyedVoices<epiano::EpianoVoice, 48> voices;
    epiano::Context context;
    struck::FollowedSettings<epiano::numParameters> settings;

    std::array<Drive, 2> drives;
    std::array<DcBlocker<>, 2> dcBlockers;              // the uneven curve of the amplifier leaves some
    std::array<Shelf, 2> lows, highs;
    double tremoloPhase = 0;
    struck::Slope drive, bass, treble;
    std::array<struck::Slope, 2> gains;
    double sampleRate = 48000;
    bool isFirstTick = true;
    std::atomic<double> tail { 0.2 };
};
}
