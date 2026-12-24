#pragma once

#include "dsp/control/NoteFamilies.h"

namespace daw::dsp
{
/** Plays as a person would: not quite on time, not all equally loud.

    Notes can only be late, never early, because an effect can't know what comes next. What happens
    to a note follows from its place in the song, so every pass and every export are the same. */
class HumaniseDevice final : public Processor
{
public:
    enum Parameter : std::size_t { time, velocity, length, chance, drift, seed, bypass, numParameters };

    HumaniseDevice();

    std::string_view id() const override                        { return "humanise"; }
    std::string_view name() const override                      { return "Humanize"; }
    bool changesNotes() const override                          { return true; }
    std::span<const ParameterInfo> parameters() const override;

    void prepare (const Setup& s) override                      { sampleRate = s.sampleRate; reset(); }
    void reset() override;
    void setParameter (std::size_t index, float value) override { values[index] = value; }
    void process (Block&) override {}
    void processNotes (Block&, NoteOutput&) override;

    /** How late a note at a place in the song is, from 0 to 1. `drift` from 0 to 1 says how much notes
        in a row have in common. For the display too. */
    static double lateness (std::uint64_t seed, std::int64_t step, int pitch, double drift);

private:
    std::array<float, numParameters> values {};
    double sampleRate = 48000;
    std::int64_t playedByHand = 0;                              // notes that came while the song stood still
    NoteScheduler scheduler { NoteScheduler::SamePitch::restarted };
    NoteFamilies families { scheduler };

    void play (const NoteEvent&, const Transport&);
};
}
