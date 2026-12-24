#pragma once

#include "commands/ControllerCommands.h"
#include "commands/Session.h"
#include <mutex>

namespace daw::recording
{
/** Moves values of the project with the knobs and faders of MIDI controllers, and connects them: whatever was
    asked for takes the first knob that is touched. Turning a knob is one undo step, like a drag. Message thread
    only, apart from what the MIDI thread calls. */
class Knobs final : private te::PhysicalMidiInputDevice::Listener, private juce::AsyncUpdater, private juce::Timer, private juce::ChangeListener
{
public:
    /** The track being worked on is asked for when a link for all projects needs it. */
    Knobs (commands::Session&, std::function<Ref()> currentTrack);
    ~Knobs() override;

    /** The next knob that moves is connected with this value, in this project or in all. */
    void learn (const commands::PropertyRef& value, bool isEverywhere);
    void stopLearning();
    const std::optional<commands::PropertyRef>& learning() const        { return wanted; }

    std::function<void()> onChange;                     // learning has begun or ended
    std::function<void (juce::String)> onConnected;     // with a sentence that says what with what
    std::function<void (const Error&)> onProblem;

    /** A knob has moved to a position from 0 to 127. Any thread. */
    void moved (int cc, int channel, int position);

    /** Ends the turn that is going on, as when the hand has rested for a while. */
    void finishTurn();

    /** Does at once what was put off. For tests. */
    void handleNow()                                    { handleUpdateNowIfNeeded(); }

private:
    struct Move { int cc = 0, channel = 0, position = 0; };

    /** A value that a knob holds. One that stands elsewhere waits until the knob comes by, so that nothing jumps. */
    struct Held { Ref target; std::string property; int lastPosition = -1; bool isHeld = false; float left = -1; };     // where the knob left it, 0 to 1

    commands::Session& session;
    const std::function<Ref()> currentTrack;
    std::optional<commands::PropertyRef> wanted;
    bool wantsEverywhere = false;

    std::mutex mutex;                                   // of moves only
    std::vector<Move> moves;                            // the latest of each knob

    std::vector<Held> held;
    std::vector<commands::Session::PropertyValue> turned;       // in the open gesture
    bool isTurning = false;

    static constexpr int restMilliseconds = 500;        // after which another turn is another step

    void handleIncomingMidiMessage (const juce::MidiMessage&) override;
    void handleAsyncUpdate() override;
    void timerCallback() override                       { finishTurn(); }
    void changeListenerCallback (juce::ChangeBroadcaster*) override     { listen(); }     // one was plugged in or out
    void listen();
    void connect (const Move&);
    void turn (const commands::PropertyRef&, int position);
    bool takesHold (const commands::PropertyRef&, int position, float now);
};
}
