#pragma once

#include "dsp/control/KeySetting.h"
#include "dsp/control/NoteFamilies.h"

namespace daw::dsp
{
/** Plays a chord for every key. */
class ChordDevice final : public Processor
{
public:
    enum Parameter : std::size_t
    {
        type, inKey, inversion, spread, strum, direction, tilt,
        note1, note2, note3, note4, note5, note6,
        follow, root, scale, bypass, numParameters
    };

    static constexpr int maxNotes = 7;

    struct Chord
    {
        std::array<int, maxNotes> pitches {};                   // from low to high
        int size = 0;
    };

    ChordDevice();

    std::string_view id() const override                        { return "chord"; }
    std::string_view name() const override                      { return "Chord"; }
    bool changesNotes() const override                          { return true; }
    std::span<const ParameterInfo> parameters() const override;

    void prepare (const Setup& s) override                      { sampleRate = s.sampleRate; reset(); }
    void reset() override;
    void setParameter (std::size_t index, float value) override { values[index] = value; }
    void process (Block&) override {}
    void processNotes (Block&, NoteOutput&) override;

    /** What a key plays with some settings, given as the values of the parameters. For the display too. */
    static Chord chordFor (int pitch, std::span<const float> settings, const keysetting::Key&);

private:
    std::array<float, numParameters> values {};
    double sampleRate = 48000;
    bool isUpstroke = false;                                    // of the last chord, when the direction alternates
    NoteScheduler scheduler { NoteScheduler::SamePitch::shared };
    NoteFamilies families { scheduler };

    void play (const NoteEvent&, const keysetting::Key&);
};
}
