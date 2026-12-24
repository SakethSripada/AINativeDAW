#pragma once

#include "dsp/spectral/Fft.h"
#include <span>
#include <vector>

namespace daw::dsp
{
/** The curve that the partials of a sound reach up to. For a voice that is the shape of the mouth, whatever
    note it sings. It goes from the top of one partial to the next, or over the loudest places in turn where
    there is no note, as in a consonant. For background threads. */
class SpectralEnvelope
{
public:
    SpectralEnvelope (std::span<const float> window, double sampleRate);

    /** Takes size / 2 + 1 magnitudes of audio under that window. */
    void measure (std::span<const float> magnitudes);

    /** Natural logarithm of the magnitude, at a bin that needn't be whole. */
    float at (double bin) const;

private:
    const int size;
    const double sampleRate;
    Fft fft;
    AlignedVector similarity, spectrum;                 // to itself a while later
    std::vector<float> similarityOfWindow, curve;

    void measureSimilarity (std::span<const float> magnitudes);

    /** In samples, or 0 without a note. */
    int findPeriod() const;
};
}
