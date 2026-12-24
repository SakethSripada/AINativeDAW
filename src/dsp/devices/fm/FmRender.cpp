#include "dsp/devices/fm/FmSound.h"
#include "dsp/core/Math.h"

namespace daw::dsp::fm
{
namespace
{
int roundedUp (int samples)         { return (samples + 7) & ~7; }
}

/** The envelope and the level of an operator at every sample of the piece. */
void FmSound::renderAmplitude (int index, int samples, int oversampling)
{
    auto& o = operators[(std::size_t) index];
    auto& out = shared.scratch.amplitude[(std::size_t) index];
    const int voiceSamples = samples * oversampling;

    float envelope[samplesPerTick + 1];
    o.envelope.render (envelope, samples, o.settings);
    envelope[samples] = (float) o.envelope.level();

    if (oversampling == 1)
        std::copy_n (envelope, samples, out);
    else
        for (int i = 0; i < samples; ++i)
        {
            out[2 * i] = envelope[i];
            out[2 * i + 1] = 0.5f * (envelope[i] + envelope[i + 1]);
        }

    for (int i = 0; i < voiceSamples; ++i)
        out[i] *= (o.gain.value + o.gain.step * (float) i) * (o.power.ramp.value + o.power.ramp.step * (float) i);

    std::fill (out + voiceSamples, out + roundedUp (voiceSamples), 0.0f);
}

/** Everything that turns the phase of one copy of an operator, or null if nothing does. */
const float* FmSound::renderOffset (int index, int copy, std::uint8_t by, int voiceSamples)
{
    if (by == 0) return nullptr;
    auto& sum = shared.scratch.offset[(std::size_t) index][(std::size_t) copy];
    std::fill_n (sum, roundedUp (voiceSamples), 0.0f);

    for (int from = 0; from < numOperators; ++from)
    {
        if ((by & (1u << from)) == 0) continue;
        const auto& depth = modulation[(std::size_t) index][(std::size_t) from];
        const float* signal = shared.scratch.output[(std::size_t) from][(std::size_t) copy];
        Signal late;

        // An operator with a lower number always comes with the delay it would have in a circle, so
        // that closing or opening one makes no jump.
        if (from < index)
        {
            const auto& o = operators[(std::size_t) from];
            late[0] = 0.5f * (o.last[copy] + o.beforeLast[copy]);
            late[1] = 0.5f * (signal[0] + o.last[copy]);
            for (int n = 2; n < roundedUp (voiceSamples); ++n) late[n] = 0.5f * (signal[n - 1] + signal[n - 2]);
            signal = late;
        }

        shared.kernels.mixIn (sum, signal, depth.value, depth.step, voiceSamples);
    }

    return sum;
}

void FmSound::renderSingle (int index, int voiceSamples)
{
    auto& o = operators[(std::size_t) index];
    auto& output = shared.scratch.output[(std::size_t) index];
    const auto& amplitude = shared.scratch.amplitude[(std::size_t) index];

    for (int copy = 0; copy < numCopies; ++copy)
    {
        const auto c = (std::size_t) copy;
        shared.kernels.pass ({ o.phase[c], o.increment[c], o.incrementStep[c], &o.wave, renderOffset (index, copy, inputs[(std::size_t) index], voiceSamples), output[c], voiceSamples });
    }

    if (! o.noiseShare.isOff()) addNoise (index, voiceSamples);

    for (std::size_t c = 0; c < (std::size_t) numCopies; ++c)
        for (int n = 0; n < roundedUp (voiceSamples); ++n) output[c][n] *= amplitude[n];
}

/** Sixteen random values for each cycle, the same for all copies, in place of the waveform or part of it. */
void FmSound::addNoise (int index, int voiceSamples)
{
    constexpr double valuesPerCycle = 16;
    auto& o = operators[(std::size_t) index];
    auto& output = shared.scratch.output[(std::size_t) index];
    const auto& part = o.noiseShare.ramp;

    for (int n = 0; n < voiceSamples; ++n)
    {
        const float hiss = o.noise[0] + (o.noise[1] - o.noise[0]) * (float) o.noisePosition, share = part.value + part.step * (float) n;
        for (std::size_t c = 0; c < (std::size_t) numCopies; ++c) output[c][n] += (hiss - output[c][n]) * share;

        const double cycles = (double) (std::int32_t) (o.increment[0] + (std::uint32_t) n * (std::uint32_t) o.incrementStep[0]) * 0x1p-32;
        o.noisePosition += std::min (1.0, std::abs (cycles) * valuesPerCycle);

        if (o.noisePosition >= 1.0)
        {
            o.noisePosition -= 1.0;
            o.noise = { o.noise[1], o.random.bipolar() };
        }
    }
}

void FmSound::renderLoop (const Graph::Step& step, int voiceSamples)
{
    OperatorLoop loop;
    loop.numActive = step.numMembers;
    loop.numCopies = numCopies;
    loop.numSamples = voiceSamples;

    std::uint8_t members = 0;
    for (int i = 0; i < step.numMembers; ++i) members = (std::uint8_t) (members | (1u << step.members[(std::size_t) i]));

    for (int i = 0; i < step.numMembers; ++i)
    {
        const int index = step.members[(std::size_t) i];
        const auto place = (std::size_t) index;
        auto& o = operators[place];
        auto& to = loop.operators[i];
        const auto outside = (std::uint8_t) (inputs[place] & ~members);
        const float* offset = nullptr;

        std::copy (o.phase.begin(), o.phase.end(), to.phase);
        std::copy (o.increment.begin(), o.increment.end(), to.increment);
        std::copy (o.incrementStep.begin(), o.incrementStep.end(), to.incrementStep);
        std::copy (std::begin (o.last), std::end (o.last), to.last);
        std::copy (std::begin (o.beforeLast), std::end (o.beforeLast), to.beforeLast);
        for (int copy = 0; copy < numCopies; ++copy) offset = renderOffset (index, copy, outside, voiceSamples);

        to.wave = &o.wave;
        to.amplitude = shared.scratch.amplitude[place];
        to.offset = offset != nullptr ? shared.scratch.offset[place].data() : nullptr;
        to.output = shared.scratch.output[place].data();

        for (int by = 0; by < step.numMembers; ++by)
        {
            const int from = step.members[(std::size_t) by];
            if ((inputs[place] & (1u << from)) == 0) continue;
            const auto& depth = modulation[place][(std::size_t) from];
            loop.links[loop.numLinks++] = { i, by, from <= index, depth.value, depth.step };
        }
    }

    shared.kernels.loop (loop);
}

void FmSound::addToBuses (int index, VoiceBuffers& buffers, int voiceSamples)
{
    const auto& o = operators[(std::size_t) index];
    const auto& signals = shared.scratch.output[(std::size_t) index];
    Signal left, right;
    std::fill_n (left, roundedUp (voiceSamples), 0.0f);
    std::fill_n (right, roundedUp (voiceSamples), 0.0f);

    for (std::size_t c = 0; c < (std::size_t) numCopies; ++c)
    {
        shared.kernels.mixIn (left, signals[c], copyLeft[c].value, copyLeft[c].step, voiceSamples);
        shared.kernels.mixIn (right, signals[c], copyRight[c].value, copyRight[c].step, voiceSamples);
    }

    for (std::size_t b = 0; b < numBuses; ++b)
    {
        if (o.bus[b].isOff()) continue;
        const auto& share = o.bus[b].ramp;

        for (int n = 0; n < voiceSamples; ++n)
        {
            const float at = (float) n, part = share.value + share.step * at;
            buffers.buses[b].left[n] += left[n] * part * (o.left.value + o.left.step * at);
            buffers.buses[b].right[n] += right[n] * part * (o.right.value + o.right.step * at);
        }
    }
}

/** The state of an operator after the piece. */
void FmSound::moveOn (int index, int voiceSamples)
{
    auto& o = operators[(std::size_t) index];
    const auto n = (std::uint32_t) voiceSamples;

    for (std::size_t c = 0; c < (std::size_t) numCopies; ++c)
    {
        const auto step = (std::uint32_t) o.incrementStep[c];
        o.phase[c] += n * o.increment[c] + n * (n - 1) / 2 * step;
        o.increment[c] += n * step;
    }

    o.wave.share = std::min (1.0f, o.wave.share + o.wave.step * (float) voiceSamples);
    for (auto* ramp : { &o.gain, &o.left, &o.right, &o.power.ramp, &o.noiseShare.ramp }) ramp->advance (voiceSamples);
    for (auto& b : o.bus) b.ramp.advance (voiceSamples);
}

void FmSound::render (const VoiceContext& c, VoiceBuffers& buffers, int samples)
{
    const int voiceSamples = samples * c.oversampling;

    for (int i = 0; i < numOperators; ++i)
    {
        if ((graph.needed & (1u << i)) != 0)            renderAmplitude (i, samples, c.oversampling);
        else if (operators[(std::size_t) i].isAwake)    operators[(std::size_t) i].envelope.advance (samples, operators[(std::size_t) i].settings);
    }

    for (int s = 0; s < graph.numSteps; ++s)
    {
        const auto& step = graph.steps[(std::size_t) s];
        if (step.isLoop) renderLoop (step, voiceSamples);
        else             renderSingle (step.members[0], voiceSamples);
    }

    for (int i = 0; i < numOperators; ++i)
    {
        if ((heard & (1u << i)) != 0) addToBuses (i, buffers, voiceSamples);

        if ((graph.needed & (1u << i)) != 0)
            for (std::size_t copy = 0; copy < (std::size_t) numCopies; ++copy)
            {
                auto& o = operators[(std::size_t) i];
                const float* signal = shared.scratch.output[(std::size_t) i][copy];
                o.beforeLast[copy] = voiceSamples > 1 ? signal[voiceSamples - 2] : o.last[copy];
                o.last[copy] = signal[voiceSamples - 1];
            }

        if (operators[(std::size_t) i].isAwake) moveOn (i, voiceSamples);
    }

    for (std::size_t copy = 0; copy < copyLeft.size(); ++copy)
        for (auto* ramp : { &copyLeft[copy], &copyRight[copy] }) ramp->advance (voiceSamples);

    for (auto& row : modulation)
        for (auto& index : row) index.advance (voiceSamples);
}
}
