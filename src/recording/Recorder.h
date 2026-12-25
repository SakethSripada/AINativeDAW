#pragma once

#include "engine/Transport.h"
#include "recording/Heard.h"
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
    Recorder (commands::Session&, Transport&, Inputs&);
    ~Recorder() override;

    /** Starts at the playhead, or where the playhead is now if the song is playing. Going around
        some bars or a clip, it records in rounds. */
    Status start (int countInBars = 0);

    /** Whether each round of notes is a take of its own, rather than added to what was there. */
    void setKeepsPassesAsTakes (bool shouldKeep)        { keepsPasses = shouldKeep; }
    bool keepsPassesAsTakes() const                     { return keepsPasses; }

    /** Stops playback too, as the user has chosen it to stop, and returns the new clips. Nothing played is not an error. */
    Result<std::vector<Ref>> stop();
    void discard();

    bool isRecording() const;

    /** What has come in so far, once it is asked to update. */
    Heard& heard()                                      { return sofar; }

    /** For a recording that ended without stop(), with its clips or why the project couldn't take it. The
        transport ends one when the playhead goes elsewhere, and the sound card when it goes or changes. */
    enum class Ending { transport, soundCard };
    std::function<void (Result<std::vector<Ref>>, Ending)> onEnded;

private:
    commands::Session& session;
    Transport& transport;
    Inputs& inputs;
    te::TransportControl& control;
    Takes takes;
    Heard sofar { control, transport };
    bool isStopping = false, keepsPasses = false;
    Ending ending = Ending::transport;

    Result<std::vector<Ref>> keep();

    void recordingAboutToStop (te::InputDeviceInstance&, te::EditItemID) override;
    void recordingFinished (te::InputDeviceInstance&, te::EditItemID, const juce::ReferenceCountedArray<te::Clip>&) override;
    void handleAsyncUpdate() override;
};
}
