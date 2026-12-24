#pragma once

#include "dsp/stretch/PhaseVocoder.h"
#include <memory>

namespace daw::dsp
{
/** Stretches drums hit by hit. Each is played as it was recorded for a moment and only what rings after it is
    stretched, without hearing the next one coming: stretching everything at once would spread that over
    the time before it. For background threads. */
class HitStretcher
{
public:
    /** The map and the attacks count frames, the attacks in order. The recording must outlive it. */
    HitStretcher (Recording&, const TimeMap&, std::vector<double> attacks);

    void read (int count, float* const* destination);

private:
    /** One hit without the next. */
    class Alone final : public Recording
    {
    public:
        Alone (Recording& s, std::int64_t a, std::int64_t b, std::int64_t r) : Recording (s.channels(), s.frames(), s.sampleRate()), source (s), from (a), to (b), ringsFrom (r) {}
        void read (std::int64_t start, int count, float* const* destination) override;

    private:
        Recording& source;
        const std::int64_t from, to, ringsFrom;
    };

    struct Hit
    {
        const TimeMap map;
        Alone sound;
        PhaseVocoder vocoder;
        const std::int64_t end;                         // of output

        Hit (Recording&, TimeMap, int size, std::int64_t in, std::int64_t nextIn, std::int64_t out, std::int64_t nextOut, int overlap);
    };

    Recording& source;
    std::vector<double> attacks;                        // whole frames
    const TimeMap map;
    const int size, overlap;
    std::int64_t position = 0;
    std::size_t next = 0;                               // attack, which begins what follows
    std::unique_ptr<Hit> current, following;
    std::vector<float> faded[Recording::maxChannels];

    std::int64_t outputOf (std::size_t attack) const;
    std::unique_ptr<Hit> begin (std::size_t attack) const;
};
}
