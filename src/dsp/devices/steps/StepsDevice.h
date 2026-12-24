#pragma once

#include "dsp/control/Smoother.h"
#include "dsp/core/Handoff.h"
#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/steps/StepLanes.h"
#include "dsp/devices/timegate/ReadHeads.h"
#include "dsp/filter/Svf.h"
#include "dsp/grain/PitchShifter.h"

namespace daw::dsp
{
/** Six rows of steps in time with the song: volume, filter, pan, pitch, repeats and reverse.

    Which step plays follows from the song's position alone, and the last two rows find their sound in
    the time gate's history by the beat it belongs to. So a bar comes out the same on every pass, after
    a seek and in a render. While the song stands still, the sound passes unchanged. */
class StepsDevice final : public Processor
{
public:
    enum Parameter : std::size_t { rate, swing, gate, smoothing, fade, volumeDepth, filterDepth, panDepth, pitchDepth, resonance, mix, output, bypass, numParameters };

    StepsDevice();
    static std::unique_ptr<Processor> create();

    std::string_view id() const override                        { return "steps"; }
    std::string_view name() const override                      { return "Step Effects"; }
    std::span<const ParameterInfo> parameters() const override;
    std::span<const DataInfo> data() const override;
    DataResult prepareData (std::size_t index, std::string_view text) const override    { return steps::parseLane ((steps::Lane) index, text); }
    void setData (std::size_t index, std::shared_ptr<const PreparedData>) override;

    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override     { values[index] = value; }
    void process (Block&) override;
    int latencySamples() const override                         { return latency; }
    double tailSeconds() const override;

    /** The step of the song that plays, from 1, going round after stepCycle; 0 while the song stands still. */
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t index) const override         { return index == 0 ? shownStep.load (std::memory_order_relaxed) : index == 1 ? frame.inputDb() : frame.outputDb(); }

    /** A number of steps in which rows of most lengths come round together. */
    static constexpr int stepCycle = 1441440;

private:
    static constexpr int latency = PitchShifter::delayAtRest;

    /** A step of the song, and where in it a beat is. */
    struct Step
    {
        std::int64_t index = 0;
        double start = 0, length = 0.25, within = 0;            // in beats
    };

    Step stepAt (double beat) const;
    timegate::ReadHeads::Target placeFor (const Step&, double beat, double beatsPerSample) const;
    void setTargets (const Step*);
    StereoFrame transpose (StereoFrame);
    StereoFrame shape (StereoFrame);
    float laneAt (steps::Lane lane, std::int64_t step) const    { return handoffs[lane].latest()->at (step); }

    std::array<float, numParameters> values {};
    std::array<Handoff<steps::LaneSteps>, steps::numLanes> handoffs;

    double sampleRate = 48000, lastTempo = 120, stepBeats = 0.25;
    bool wasPlaying = false;
    timegate::SongHistory history;
    timegate::ReadHeads heads;
    PitchShifter shifter;
    LinearSmoother shifted;                                     // how much of it is heard, instead of the sound as it is
    float shift = 0;                                            // semitones it is set to
    std::array<StereoFrame, latency> late {};
    int latePosition = 0;

    LinearSmoother volume, tone, side;                          // what the rows make of the sound, on their way to the next step
    float shownTone = 0, shownResonance = -1;                   // that the filters are set for
    std::array<Svf, 2> lows, highs;
    Svf::Coefficients lowPass, highPass;

    EffectFrame frame;
    std::atomic<float> shownStep { 0 };
};
}
