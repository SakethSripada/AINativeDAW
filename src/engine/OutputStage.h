#pragma once

#include "model/Project.h"

namespace daw
{
/** What two versions of a project share while they play side by side: where the original is,
    which of the two is heard, and how loud each is. The audio thread and the message thread
    both use it, so everything in it is atomic. */
struct SharedPlayback
{
    // Written by the original as it plays, in samples. The reference counts the samples that the
    // device has played, which is the same clock for both.
    std::atomic<std::int64_t> position { 0 }, reference { 0 }, loopStart { 0 }, loopEnd { 0 };
    std::atomic<bool> isPlaying { false };

    /** Whether the alternative plays exactly where the original does. Until then it isn't heard. */
    std::atomic<bool> isInStep { false };

    std::atomic<bool> wantsAlternative { false };

    // LUFS since both began to be measured, and the gains that bring the louder one down.
    std::atomic<float> originalLoudness { -100.0f }, alternativeLoudness { -100.0f };
    std::atomic<float> originalGain { 1.0f }, alternativeGain { 1.0f };
    std::atomic<int> measurement { 0 };                 // goes up to measure both afresh
};

/** The last thing a project's sound goes through. The original's passes its sound on and notes
    where it is. The alternative's follows it to the sample, wherever playback jumps or loops.

    Tracktion can sync one edit to another too, but only by the bar, and it gives up when the
    user moves the playhead. */
class OutputStage final : private te::TransportControl::Listener
{
public:
    enum class Role { original, alternative };

    OutputStage (te::Edit&, Role, std::shared_ptr<SharedPlayback>);
    ~OutputStage() override;

private:
    te::Edit& edit;
    const Role role;
    std::shared_ptr<SharedPlayback> shared;

    void install();
    void playbackContextChanged() override      { install(); }
};
}
