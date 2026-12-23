#include "Waveshaper.h"

namespace daw::dsp
{
namespace
{
/** Averaging a curve between two samples delays it by half a sample and dulls it by
    cos (w / 2). These symmetrical taps are the maximally flat inverse: they add three and a
    half samples and leave a response of 1 - sin (w / 2)^8, which is within 0.002 dB at
    20 kHz with 4x oversampling. */
constexpr std::array correction { -0.0078125f, 0.0703125f, -0.2890625f, 0.7265625f };
constexpr int correctionHistory = 2 * (int) correction.size() - 1;
constexpr int correctionDelay = (int) correction.size();
constexpr double smallestStep = 1.0e-4;
}

void Waveshaper::prepare (const Options& options)
{
    oversampler.prepare ({ options.factor, options.filter, options.sampleRate, options.maxBlockSize,
                           options.factor > 1 ? correctionDelay : 0 });

    for (auto& c : channels)
        c.shaped.assign ((std::size_t) (correctionHistory + options.maxBlockSize * options.factor), 0.0f);

    inputs.assign ((std::size_t) (options.maxBlockSize * options.factor + 1), 0.0);
    integrals = inputs;
    reset();
}

void Waveshaper::reset()
{
    oversampler.reset();

    for (auto& c : channels)
    {
        std::fill (c.shaped.begin(), c.shaped.end(), 0.0f);
        c.previous = 0;
    }
}

void Waveshaper::process (float* left, float* right, int numSamples, const Control& control)
{
    const auto high = oversampler.up (left, right, numSamples);
    const int factor = oversampler.factor();
    float* signals[] { high.left, high.right };

    for (std::size_t c = 0; c < channels.size(); ++c)
    {
        auto& channel = channels[c];
        float* shaped = channel.shaped.data() + correctionHistory;

        if (control.isConstant && numSamples > 0)
            shape (signals[c], shaped, high.numSamples, channel, control.bias[0], control.shape[0]);
        else
            for (int n = 0; n < numSamples; ++n)
                shape (signals[c] + n * factor, shaped + n * factor, factor, channel, control.bias[n], control.shape[n]);

        if (factor == 1)
        {
            std::copy_n (shaped, high.numSamples, signals[c]);
            continue;
        }

        std::fill_n (signals[c], high.numSamples, 0.0f);

        for (int k = 0; k < (int) correction.size(); ++k)
        {
            const float* a = shaped - k;
            const float* b = shaped - correctionHistory + k;

            for (int n = 0; n < high.numSamples; ++n)
                signals[c][n] += correction[(std::size_t) k] * (a[n] + b[n]);
        }

        std::copy_n (channel.shaped.data() + high.numSamples, correctionHistory, channel.shaped.data());
    }

    oversampler.down (left, right, numSamples);
}

void Waveshaper::shape (const float* input, float* output, int numSamples, Channel& channel, float bias, float parameter)
{
    withCurve (curve, parameter, [&] (const auto& f)
    {
        const float rest = f.value (bias);

        if (oversampler.factor() == 1)
        {
            for (int n = 0; n < numSamples; ++n)
                output[n] = f.value (input[n] + bias) - rest;

            return;
        }

        double* x = inputs.data();
        double* integral = integrals.data();
        x[0] = channel.previous + bias;

        for (int n = 0; n < numSamples; ++n)
            x[n + 1] = (double) input[n] + bias;

        for (int n = 0; n <= numSamples; ++n)
            integral[n] = f.integral (x[n]);

        for (int n = 0; n < numSamples; ++n)
        {
            // The mean of the curve between two samples is the slope of its integral. That loses
            // precision as the step shrinks, while the curve's value at the midpoint becomes exact.
            const double step = x[n + 1] - x[n];
            const bool isSmall = std::abs (step) < smallestStep;
            const double slope = (integral[n + 1] - integral[n]) / (isSmall ? 1.0 : step);
            const float midpoint = f.value ((float) (0.5 * (x[n + 1] + x[n])));
            output[n] = (isSmall ? midpoint : (float) slope) - rest;
        }

        channel.previous = input[numSamples - 1];
    });
}
}
