#pragma once

#include "dsp/control/KeySetting.h"
#include "dsp/control/NoteFamilies.h"

namespace daw::dsp
{
/** Repeats every note, each time softer or somewhere else. The repeats are notes, so the
    instrument plays them afresh. */
class NoteEchoDevice final : public Processor
{
public:
    enum Parameter : std::size_t { repeats, time, pitch, velocity, length, inKey, follow, root, scale, bypass, numParameters };

    NoteEchoDevice();

    std::string_view id() const override                        { return "noteecho"; }
    std::string_view name() const override                      { return "Note Echo"; }
    bool changesNotes() const override                          { return true; }
    std::span<const ParameterInfo> parameters() const override;

    void prepare (const Setup& s) override                      { sampleRate = s.sampleRate; reset(); }
    void reset() override;
    void setParameter (std::size_t index, float value) override { values[index] = value; }
    void process (Block&) override {}
    void processNotes (Block&, NoteOutput&) override;

private:
    std::array<float, numParameters> values {};
    double sampleRate = 48000;
    NoteScheduler scheduler { NoteScheduler::SamePitch::restarted };
    NoteFamilies families { scheduler };

    void play (const NoteEvent&, const Transport&);
};
}
