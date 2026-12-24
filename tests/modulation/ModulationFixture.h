#pragma once

#include "commands/SessionFixture.h"
#include "modulation/Modulator.h"

namespace daw::test
{
/** A device whose output is the value of its one parameter, so a render shows the movement of a
    modulator sample by sample. */
struct ValueProbe final : dsp::Processor
{
    static constexpr dsp::ParameterInfo table[] { { "value", "Value", 0, 1, 0.5f } };
    float value = 0.5f;

    std::string_view id() const override                                { return "valueprobe"; }
    std::string_view name() const override                              { return "Value Probe"; }
    bool isInstrument() const override                                  { return true; }
    std::span<const dsp::ParameterInfo> parameters() const override     { return table; }
    void prepare (const dsp::Setup&) override                           {}
    void reset() override                                               {}
    void setParameter (std::size_t, float v) override                   { value = v; }

    void process (dsp::Block& block) override
    {
        for (int i = 0; i < block.numSamples; ++i) block.left[i] = block.right[i] = value;
    }
};

/** Makes a sound with sharp edges and pauses that follows only from the time. */
struct Pulses final : dsp::Processor
{
    double rate = 44100;

    std::string_view id() const override                                { return "pulses"; }
    std::string_view name() const override                              { return "Pulses"; }
    bool isInstrument() const override                                  { return true; }
    std::span<const dsp::ParameterInfo> parameters() const override     { return {}; }
    void prepare (const dsp::Setup& s) override                         { rate = s.sampleRate; }
    void reset() override                                               {}
    void setParameter (std::size_t, float) override                     {}

    void process (dsp::Block& block) override
    {
        const auto start = std::llround (block.transport.beatPosition * 60.0 / block.transport.beatsPerMinute * rate);

        for (int i = 0; i < block.numSamples; ++i)
        {
            const double seconds = (double) (start + i) / rate, inPulse = std::fmod (seconds, 0.37);
            block.left[i] = block.right[i] = inPulse > 0 && inPulse < 0.09 ? 0.7f * (float) std::sin (seconds * 1300.0) : 0.0f;
        }
    }
};

struct ModulationFixture : SessionFixture
{
    ModulationFixture()
    {
        if (devices::findType ("valueprobe") == nullptr)
        {
            devices::addType ({ "valueprobe", "Value Probe", "Test", [] () -> std::unique_ptr<dsp::Processor> { return std::make_unique<ValueProbe>(); } });
            devices::addType ({ "pulses", "Pulses", "Test", [] () -> std::unique_ptr<dsp::Processor> { return std::make_unique<Pulses>(); } });
        }
    }

    static constexpr double sampleRate = 44100;

    /** The song as floating point, up to this many seconds. */
    std::vector<float> play (double seconds, int blockSize = 512, double from = 0)
    {
        const auto audio = renderAudio (session.project(), { .from = from, .to = from + seconds, .blockSize = blockSize, .bitDepth = 32 });
        return { audio.getReadPointer (0), audio.getReadPointer (0) + audio.getNumSamples() };
    }

    static float largestDifference (const std::vector<float>& a, const std::vector<float>& b, std::size_t offset = 0)
    {
        float largest = 0;
        for (std::size_t i = 0; i < std::min (a.size() - offset, b.size()); ++i) largest = std::max (largest, std::abs (a[i + offset] - b[i]));
        return largest;
    }
};
}
