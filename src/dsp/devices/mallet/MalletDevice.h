#pragma once

#include "dsp/devices/mallet/MalletVoice.h"
#include "dsp/filter/DcBlocker.h"
#include "dsp/struck/FollowedSettings.h"
#include <atomic>

namespace daw::dsp
{
/** Bars, bells and strings that are struck or plucked, modeled as the modes they vibrate in. */
class MalletDevice final : public Processor
{
public:
    MalletDevice();

    std::string_view id() const override                        { return "mallet"; }
    std::string_view name() const override                      { return "Mallets and Strings"; }
    bool isInstrument() const override                          { return true; }
    std::span<const ParameterInfo> parameters() const override  { return mallet::parameterTable; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                         { return voices.latencySamples(); }
    double tailSeconds() const override                         { return tail.load (std::memory_order_relaxed); }

private:
    void tick();
    void resonate (struck::Piece&, int samples);
    void tuneBody();
    void updateTail();

    struck::KeyedVoices<mallet::MalletVoice, 48> voices;
    struck::FollowedSettings<mallet::numParameters> settings;
    mallet::Context context;
    std::array<struck::ModeBank<8>, 2> body;
    std::array<DcBlocker<>, 2> dcBlockers;              // a push bends a bar as well as setting it off, which air doesn't carry
    int bodyModel = -1;
    struck::Slope bodyShare, gain;
    double motorPhase = 0, sampleRate = 48000;
    float nextMotorGain = 1;
    bool isFirstTick = true;
    std::atomic<double> tail { 1 };
};
}
