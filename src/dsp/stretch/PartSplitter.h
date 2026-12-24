#pragma once

#include "dsp/stretch/SpectralSplitter.h"

namespace daw::dsp
{
/** Splits a recording into what goes on for a while at one pitch and what comes and goes at every pitch at
    once: tones and hits.

    A tone is a line along time in the spectrum and a hit one across it, so each keeps what is strong
    along its own line (Fitzgerald, "Harmonic/Percussive Separation using Median Filtering", 2010). */
class PartSplitter final : public SpectralSplitter
{
public:
    /** The source must outlive it. */
    explicit PartSplitter (Recording& s) : SpectralSplitter (s, alongTime / 2) {}

    Recording& tones()                  { return first(); }
    Recording& hits()                   { return rest(); }

private:
    static constexpr int alongTime = 17, acrossPitch = 17;
    std::vector<float> steady, wide, padded, work;

    void take (const Frames&, int frame, Spectrum* first) override;
};

/** Splits a stereo recording into what is in the middle, the same on both sides, and everything else. In most
    songs the voice is in the middle, and so are the bass, the kick and the snare. */
class CenterSplitter final : public SpectralSplitter
{
public:
    /** The source must outlive it and have two channels. */
    explicit CenterSplitter (Recording& s) : SpectralSplitter (s, 1) {}

    Recording& center()                 { return first(); }
    Recording& sides()                  { return rest(); }

private:
    void take (const Frames&, int frame, Spectrum* first) override;
};
}
