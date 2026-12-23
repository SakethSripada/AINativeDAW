#pragma once

#include "recording/Inputs.h"
#include "recording/Takes.h"

namespace daw::recording
{
/** Records the armed tracks and adds what was played as one undo step.

    The engine would add its own clips to the project. They are taken back out at once, and
    only what they held is kept, so that recordings are made by the same code as everything
    else. That also holds when the engine stops by itself, because the sound card was unplugged
    for example. Message thread only. */
class Recorder final : private te::TransportControl::Listener, private juce::AsyncUpdater
{
public:
    Recorder (commands::Session&, Inputs&);
    ~Recorder() override;

    /** Starts at the playhead, or where the playhead is now if the song is playing. */
    Status start (int countInBars = 0);

    /** Stops playback too, and returns the new clips. Nothing played is not an error. */
    Result<std::vector<Ref>> stop();
    void discard();

    bool isRecording() const;

    /** The project couldn't take a recording that ended by itself. */
    std::function<void (const std::string&)> onProblem;

private:
    commands::Session& session;
    Inputs& inputs;
    te::TransportControl& control;
    Takes takes;
    bool isStopping = false;

    Result<std::vector<Ref>> keep();

    void recordingAboutToStop (te::InputDeviceInstance&, te::EditItemID) override;
    void recordingFinished (te::InputDeviceInstance&, te::EditItemID, const juce::ReferenceCountedArray<te::Clip>&) override;
    void handleAsyncUpdate() override;
};
}
