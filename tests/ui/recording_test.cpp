#include "UiFixture.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;

namespace
{
/** The interface with a sound card that runs when it is told to. 120 bpm, so a bar is 2 seconds. */
struct Studio : test::UiFixture
{
    static constexpr int blockSize = 512;
    static constexpr double rate = 44100;

    te::HostedAudioDeviceInterface& card;

    Studio() : UiFixture ("a = track.add('Keys'); b = track.add('Lead'); device.add(a, 'sampler'); device.add(b, 'sampler'); track.group('All', [a])"), card (open())
    {
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        view->song().refresh();
        workspace().selectTrack (1);
    }

    te::HostedAudioDeviceInterface& open()
    {
        auto& devices = engine->getDeviceManager();
        devices.setCpuLimitBeforeMuting (1000.0);
        te::HostedAudioDeviceInterface::Parameters p;
        p.sampleRate = rate;
        p.blockSize = blockSize;
        auto& hosted = devices.getHostedAudioDeviceInterface();
        hosted.initialise (p);
        hosted.prepareToPlay (rate, blockSize);
        devices.dispatchPendingUpdates();
        return hosted;
    }

    void play (double seconds)
    {
        for (int i = 0; i < seconds * rate / blockSize; ++i)
        {
            juce::AudioBuffer<float> audio (2, blockSize);
            juce::MidiBuffer midi;
            audio.clear();
            card.processBlock (audio, midi);
        }

        view->frameClock().tick (1.0);
    }

    /** What has to come arrives as messages, sooner or later on a busy computer. JUCE runs its loop only once. */
    static void runMessagesUntil (std::function<bool()> isDone)
    {
        struct Watch final : juce::Timer
        {
            void timerCallback() override
            {
                if (isDone() || --left == 0) juce::MessageManager::getInstance()->stopDispatchLoop();
            }

            std::function<bool()> isDone;
            int left = 2000;
        };

        Watch watch;
        watch.isDone = std::move (isDone);
        watch.startTimer (5);
        juce::MessageManager::getInstance()->runDispatchLoop();
    }

    void type (char key, double seconds)
    {
        CHECK (view->typingKeys().keyPressed (juce::KeyPress (key), nullptr));
        play (seconds);                     // the key isn't really held, so the first frame lets it go
    }

    Workspace& workspace()                  { return view->state(); }
    Recording& recording()                  { return view->state().recording; }
};
}

TEST_CASE_METHOD (Studio, "the record button records the current track from the typing keyboard", "[ui][recording]")
{
    view->perform (Action::typingKeyboard);
    CHECK (recording().hasCountIn());
    view->perform (Action::countIn);
    view->perform (Action::record);
    REQUIRE (recording().isRecording());
    CHECK (recording().isArmed (1));
    play (0.5);
    type ('z', 0.25);
    type ('e', 0.25);

    const int revision = session.revision();
    view->perform (Action::record);
    CHECK_FALSE (recording().isRecording());
    CHECK_FALSE (recording().isArmed (1));              // only for that recording
    CHECK (session.revision() == revision + 1);

    const auto& scene = workspace().scene;
    REQUIRE (scene.clipList().size() == 1);
    CHECK (workspace().selection.clips() == std::vector { scene.clipList().front().number });
    const auto& notes = scene.patternList().front().notes.at (1);
    REQUIRE (notes.size() == 2);
    CHECK (notes[0].pitch == 60);
    CHECK (notes[1].pitch == 76);
}

TEST_CASE_METHOD (Studio, "playback that stops keeps the recording", "[ui][recording]")
{
    view->perform (Action::typingKeyboard);
    view->perform (Action::countIn);
    recording().setArmed (2, true);
    view->perform (Action::record);
    workspace().selectTrack (2);
    play (0.2);
    type ('q', 0.3);
    view->perform (Action::play);
    CHECK_FALSE (recording().isRecording());
    runMessagesUntil ([this] { return ! workspace().scene.clipList().empty(); });
    CHECK (workspace().scene.clipList().size() == 1);
    CHECK (recording().isArmed (2));                    // as the user left it
}

TEST_CASE_METHOD (Studio, "letters are shortcuts again when the typing keyboard is off", "[ui][recording]")
{
    auto& keys = view->typingKeys();
    CHECK_FALSE (keys.keyPressed (juce::KeyPress ('m'), nullptr));
    view->perform (Action::typingKeyboard);
    CHECK (keys.keyPressed (juce::KeyPress ('m'), nullptr));
    CHECK (keys.keyPressed (juce::KeyPress ('a'), nullptr));                // no note, but no slip into a shortcut either
    CHECK_FALSE (keys.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey), nullptr));
    CHECK_FALSE (keys.keyPressed (juce::KeyPress ('m', juce::ModifierKeys::shiftModifier, 0), nullptr));
    CHECK_FALSE (keys.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey), nullptr));
    CHECK_FALSE (keys.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey, juce::ModifierKeys::shiftModifier, 0), nullptr));     // records
    CHECK (keys.keyPressed (juce::KeyPress ('-'), nullptr));
    CHECK (keys.lowestPitch() == 48);
    view->perform (Action::typingKeyboard);
    CHECK_FALSE (keys.keyPressed (juce::KeyPress ('m'), nullptr));
}

TEST_CASE_METHOD (Studio, "a group can't be recorded, and a deleted track is no longer armed", "[ui][recording]")
{
    juce::String said;
    workspace().onProblem = [&] (juce::String text) { said = text; };
    workspace().selectTrack (3);
    view->perform (Action::record);
    CHECK_FALSE (recording().isRecording());
    CHECK (said == "Choose a track to record");

    recording().setArmed (2, true);
    CHECK (recording().isArmed (2));
    REQUIRE (session.run ("track.delete(t2)", {}));
    CHECK_FALSE (recording().isArmed (2));
}
