#pragma once

#include "dsp/filter/Svf.h"
#include <array>

namespace daw::dsp
{
/** The filter inside a voice: 12 or 24 dB per octave, with every setting free to move.

    Two state-variable stages run in series. Changing the type only fades how each stage's
    outputs are mixed, and a mix that adds up to the input is no filter at all, so even
    switching the filter on, off or from low-pass to high-pass is smooth. */
class VoiceFilter
{
public:
    enum class Type { off, lowPass12, lowPass24, highPass12, highPass24, bandPass, notch };

    void start (Type type)
    {
        mix = targetMix (type);
        running = type != Type::off;
        hasCoefficients = false;

        for (auto& stage : stages)
            stage = {};
    }

    /** Plans the next few samples. Resonance is 0 to 1. */
    void update (Type type, double hz, double resonance, int numSamples, double sampleRate)
    {
        const auto target = targetMix (type);

        if (! running)
        {
            if (type == Type::off)
                return;

            running = true;
            hasCoefficients = false;

            for (auto& stage : stages)
                stage = {};
        }

        const auto oldMix = mix;
        const double mixStep = std::min (1.0, numSamples / (0.003 * sampleRate));
        bool settled = true;

        for (std::size_t i = 0; i < mix.size(); ++i)
        {
            mix[i] += (target[i] - mix[i]) * mixStep;

            if (std::abs (target[i] - mix[i]) < 1.0e-6)
                mix[i] = target[i];

            settled = settled && mix[i] == target[i];
        }

        if (type == Type::off && settled)
        {
            running = false;
            return;
        }

        // Resonance belongs to the sharper stage. The other keeps the 24 dB slope maximally flat.
        const double q = std::sqrt (0.5) * std::pow (24.0, resonance);
        const std::array<double, 2> stageQ { type == Type::lowPass24 || type == Type::highPass24 ? q * 1.8478 : q, 0.5412 };

        for (std::size_t i = 0; i < stages.size(); ++i)
        {
            const auto design = Svf::Coefficients::design (hz, stageQ[i], sampleRate);
            const auto next = design.mix (mix[i * 3], mix[i * 3 + 1] * design.k, mix[i * 3 + 2]);
            auto& s = stages[i];

            if (! hasCoefficients)
                s.now = design.mix (oldMix[i * 3], oldMix[i * 3 + 1] * design.k, oldMix[i * 3 + 2]);

            const double scale = 1.0 / numSamples;
            s.step = { (next.c1 - s.now.c1) * scale, (next.c2 - s.now.c2) * scale, (next.c3 - s.now.c3) * scale,
                       (next.k - s.now.k) * scale, (next.high - s.now.high) * scale, (next.band - s.now.band) * scale,
                       (next.low - s.now.low) * scale };
        }

        hasCoefficients = true;
    }

    bool isRunning() const      { return running; }

    /** For voices with one channel. Don't mix with process() during a note. */
    double processMono (double x)
    {
        for (auto& s : stages)
        {
            s.advance();
            x = s.left.process (x, s.now);
        }

        return x;
    }

    void process (float& left, float& right)
    {
        double l = left, r = right;

        for (auto& s : stages)
        {
            s.advance();
            l = s.left.process (l, s.now);
            r = s.right.process (r, s.now);
        }

        left = (float) l;
        right = (float) r;
    }

private:
    struct Stage
    {
        Svf left, right;
        Svf::Coefficients now, step;

        void advance()
        {
            now.c1 += step.c1;      now.c2 += step.c2;      now.c3 += step.c3;      now.k += step.k;
            now.high += step.high;  now.band += step.band;  now.low += step.low;
        }
    };

    /** High, band (as a share of k) and low for each stage. All ones is the unfiltered input. */
    using Mix = std::array<double, 6>;

    static Mix targetMix (Type type)
    {
        switch (type)
        {
            case Type::off:         break;
            case Type::lowPass12:   return { 0, 0, 1,   1, 1, 1 };
            case Type::lowPass24:   return { 0, 0, 1,   0, 0, 1 };
            case Type::highPass12:  return { 1, 0, 0,   1, 1, 1 };
            case Type::highPass24:  return { 1, 0, 0,   1, 0, 0 };
            case Type::bandPass:    return { 0, 1, 0,   1, 1, 1 };
            case Type::notch:       return { 1, 0, 1,   1, 1, 1 };
        }

        return { 1, 1, 1, 1, 1, 1 };
    }

    std::array<Stage, 2> stages;
    Mix mix { 1, 1, 1, 1, 1, 1 };
    bool running = false, hasCoefficients = false;
};
}
