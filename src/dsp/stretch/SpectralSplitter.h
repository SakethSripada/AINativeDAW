#pragma once

#include "dsp/spectral/Fft.h"
#include "dsp/stretch/Recording.h"
#include <list>
#include <vector>

namespace daw::dsp
{
/** Splits a recording into two parts by looking at its spectrum over time. Both together are the recording
    again. What goes into the first part is up to the class that inherits from this. */
class SpectralSplitter
{
public:
    virtual ~SpectralSplitter() = default;

    Recording& first()                  { return firstView; }
    Recording& rest()                   { return restView; }

protected:
    /** The source must outlive it. `around` is how many frames before and after one are needed to split it. */
    SpectralSplitter (Recording& source, int around);

    using Spectrum = AlignedVector;

    /** The frames of a stretch of time. Spectra are ordered as in Fft; levels add up both channels. */
    struct Frames
    {
        std::vector<Spectrum> spectra[Recording::maxChannels];
        std::vector<float> levels;                      // a row of bins for each frame

        const float* levelsOf (int frame, int bins) const       { return levels.data() + frame * bins; }
    };

    /** Writes what belongs to the first part, for each channel. */
    virtual void take (const Frames&, int frame, Spectrum* first) = 0;

    const int channels, size, bins;

private:
    class View final : public Recording
    {
    public:
        View (SpectralSplitter& s, int p, const Recording& r) : Recording (r.channels(), r.frames(), r.sampleRate()), splitter (s), part (p) {}
        void read (std::int64_t start, int count, float* const* destination) override   { splitter.read (part, start, count, destination); }

    private:
        SpectralSplitter& splitter;
        const int part;
    };

    struct Block { std::int64_t number = 0; std::vector<float> audio[2][Recording::maxChannels]; };

    static constexpr int hopsPerBlock = 64, mostKept = 6;

    Recording& source;
    const int around, hop;
    Fft fft { size };
    std::vector<float> window;
    std::list<Block> blocks;                            // the last ones that were read, newest first
    View firstView, restView;

    void read (int part, std::int64_t start, int count, float* const* destination);
    const Block& block (std::int64_t number);
    Block split (std::int64_t number);
};
}
