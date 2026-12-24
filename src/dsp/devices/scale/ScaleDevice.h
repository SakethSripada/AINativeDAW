#pragma once

#include "dsp/control/KeySetting.h"
#include "dsp/control/NoteFamilies.h"
#include <optional>

namespace daw::dsp
{
/** Keeps everything that is played inside a key. */
class ScaleDevice final : public Processor
{
public:
    enum Parameter : std::size_t { follow, root, scale, mode, transpose, bypass, numParameters };
    enum class Mode { nearest, up, down, drop };

    ScaleDevice();

    std::string_view id() const override                        { return "scale"; }
    std::string_view name() const override                      { return "Scale"; }
    bool changesNotes() const override                          { return true; }
    std::span<const ParameterInfo> parameters() const override;

    void prepare (const Setup&) override                        { reset(); }
    void reset() override;
    void setParameter (std::size_t index, float value) override { values[index] = value; }
    void process (Block&) override {}
    void processNotes (Block&, NoteOutput&) override;

    /** Where a pitch ends up, or nothing if it is left out. For the display too. */
    static std::optional<int> fitted (int pitch, const keysetting::Key&, Mode);

private:
    std::array<float, numParameters> values {};
    NoteScheduler scheduler { NoteScheduler::SamePitch::shared };
    NoteFamilies families { scheduler };

    std::optional<float> target (float pitch, const keysetting::Key&) const;
};
}
