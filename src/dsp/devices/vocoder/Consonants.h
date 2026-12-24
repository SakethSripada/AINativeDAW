#pragma once

#include "dsp/filter/Svf.h"

namespace daw::dsp
{
/** Finds the hiss in a voice, its S, T and K, and gives it back on its own. */
class Consonants
{
public:
    void prepare (double sampleRate)
    {
        highPass = Svf::Coefficients::highPass (3500.0, 0.7071, sampleRate);
        fast = onePoleCoefficient (0.002, sampleRate);
        slow = onePoleCoefficient (0.012, sampleRate);
        reset();
    }

    void reset()
    {
        for (auto& f : filters) f.reset();
        highPower = allPower = share = 0;
    }

    /** Replaces both channels of one sample with their hiss. */
    void process (double& left, double& right)
    {
        const double all = left * left + right * right;
        left = filters[0].process (left, highPass);
        right = filters[1].process (right, highPass);
        const double high = left * left + right * right;
        highPower += (high - highPower) * fast;
        allPower += (all - allPower) * fast;

        // Vowels have less than a tenth of their power up here, an S most of it.
        const double wanted = std::clamp ((highPower / (allPower + 1.0e-8) - 0.12) / 0.25, 0.0, 1.0);
        share += (wanted - share) * (wanted > share ? fast : slow);
        left *= share;
        right *= share;
    }

private:
    Svf::Coefficients highPass;
    std::array<Svf, 2> filters;
    double fast = 1, slow = 1, highPower = 0, allPower = 0, share = 0;
};
}
