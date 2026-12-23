#pragma once

#include "dsp/nonlinear/Curves.h"
#include "dsp/resample/Oversampler.h"
#include <span>

namespace daw::dsp
{
/** Applies a saturation curve to a stereo signal without audible aliasing: oversampled, and
    with first-order antiderivative antialiasing above a factor of 1.

    Computes curve (x + bias) - curve (bias), so silence stays silent whatever the bias. */
class Waveshaper
{
public:
    struct Options
    {
        int factor = 4;
        Oversampler::Filter filter = Oversampler::Filter::lowLatency;
        double sampleRate = 48000;
        int maxBlockSize = 512;
    };

    /** One value per sample. Set isConstant when none of them changes in the block. */
    struct Control
    {
        const float* bias;
        const float* shape;         // see withCurve()
        bool isConstant;
    };

    /** Allocates. */
    void prepare (const Options&);
    void reset();

    /** Takes effect at once, so change it only while the output isn't heard. */
    void setCurve (Curve newCurve)      { curve = newCurve; }

    void process (float* left, float* right, int numSamples, const Control&);

    /** Depends on the options only, not on the curve. */
    int latencySamples() const          { return oversampler.latencySamples(); }

private:
    struct Channel
    {
        std::vector<float> shaped;      // history followed by the current block
        double previous = 0;            // last input to the curve
    };

    void shape (const float* input, float* output, int numSamples, Channel&, float bias, float shape);

    Oversampler oversampler;
    std::array<Channel, 2> channels;
    std::vector<double> inputs, integrals;              // the previous sample, then the current block
    Curve curve = Curve::tanh;
};
}
