#include "Studio.h"
#include "model/Clips.h"

using namespace daw;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;
using test::beat, test::bar;

namespace
{
using Fixture = test::Studio;
}

TEST_CASE_METHOD (Fixture, "played notes become a pattern of whole bars", "[recording]")
{
    REQUIRE (inputs.arm (1));
    transport.setPosition (4 * beat);
    REQUIRE (recorder.start());
    play (0.7, { { 0.5, 9.0, 60 } });
    CHECK (recorder.heard().update());
    REQUIRE (recorder.heard().notes (1).size() == 1);
    CHECK (recorder.heard().notes (1).front().isHeld);
    CHECK (beats (recorder.heard().notes (1).front().start) == Approx (5).margin (0.05));
    play (0.3);
    inputs.noteOff (60);
    play (2.0, { { 1.5, 1.9, 64 } });
    CHECK (recorder.heard().update());
    REQUIRE (recorder.heard().notes (1).size() == 2);
    CHECK_FALSE (recorder.heard().notes (1).back().isHeld);

    const int revision = session.revision();
    REQUIRE (stop() == std::vector<Ref> { { Kind::clip, 1 } });
    CHECK (session.revision() == revision + 1);

    const auto placement = patterns::findPlacement (session.project(), 1);
    REQUIRE (placement);
    CHECK (beats (placement->start) == 4);
    CHECK (beats (placement->length) == 8);

    const auto notes = notesOf (1);
    REQUIRE (notes.size() == 2);
    CHECK (beats (notes[0].start) == Approx (1.0).margin (0.06));
    CHECK (beats (notes[0].length) == Approx (1.0).margin (0.06));
    CHECK (notes[0].velocity == 90);
    CHECK (beats (notes[1].start) == Approx (5.0).margin (0.06));

    // One step takes all of it back, and nothing of the engine's own clip was left.
    REQUIRE (session.undo());
    CHECK (patterns::all (session.project()).empty());
    CHECK (te::getAudioTracks (session.project().edit())[0]->getClips().isEmpty());
    REQUIRE (session.redo());
    CHECK (notesOf (1).size() == 2);
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (session.project().tracks().empty());
}

TEST_CASE_METHOD (Fixture, "recording over a clip adds to its pattern", "[recording]")
{
    run ("clip.add(Keys, at=1, len=2bar, notes='C4@1')");
    REQUIRE (inputs.arm (1));
    REQUIRE (recorder.start());
    play (2.0, { { 1.0, 1.2, 67 } });
    CHECK (stop() == std::vector<Ref> { { Kind::clip, 1 } });

    CHECK (patterns::all (session.project()).size() == 1);
    const auto notes = notesOf (1);
    REQUIRE (notes.size() == 2);
    CHECK (notes[1].pitch == 67);
    CHECK (beats (notes[1].start) == Approx (2.0).margin (0.06));
}

TEST_CASE_METHOD (Fixture, "every time around a loop is kept", "[recording]")
{
    REQUIRE (inputs.arm (1));
    transport.setLoopRange ({ 0, 4 * beat });
    REQUIRE (recorder.start());
    play (3.5, { { 0.5, 0.7, 36 }, { 3.0, 3.2, 38 } });
    stop();

    const auto notes = notesOf (1);
    REQUIRE (notes.size() == 2);
    CHECK (notes[0].pitch == 36);
    CHECK (beats (notes[0].start) == Approx (1.0).margin (0.06));
    CHECK (notes[1].pitch == 38);
    CHECK (beats (notes[1].start) == Approx (2.0).margin (0.06));
    CHECK (beats (patterns::findPlacement (session.project(), 1)->length) == 4);
}

TEST_CASE_METHOD (Fixture, "sound is recorded where it was heard", "[recording]")
{
    const auto audioInputs = inputs.audioInputs();
    REQUIRE (! audioInputs.empty());
    REQUIRE (inputs.arm (2, audioInputs.front().id));
    transport.setPosition (2 * beat);
    REQUIRE (recorder.start());
    play (2.0, {}, { 1.0 });

    // What came in can be seen while it is recorded, a moment later because a thread of its own writes it down.
    recorder.heard().update();
    const auto loudestAt = [&]
    {
        std::pair<float, notation::Ticks> most;
        for (notation::Ticks t = 2 * beat; t < 6 * beat; t += beat / 8)
            if (const auto p = recorder.heard().peak (2, t, t + beat / 8); p && p->high > most.first) most = { p->high, t };
        return most;
    };
    for (int i = 0; i < 200 && loudestAt().first < 0.5f; ++i) juce::Thread::sleep (5);
    CHECK (loudestAt().first == Approx (0.9).margin (0.05));
    CHECK (beats (loudestAt().second) == Approx (4).margin (0.2));

    REQUIRE (stop() == std::vector<Ref> { { Kind::clip, 1 } });

    const auto clips = audioclips::all (session.project());
    REQUIRE (clips.size() == 1);
    CHECK (clips[0]->getPosition().getStart().inSeconds() == Approx (1.0).margin (0.001));

    const auto file = audioclips::fileOf (*clips[0]);
    REQUIRE (file.existsAsFile());
    CHECK (file.getParentDirectory() == projectFolder.getFile().getChildFile ("Recordings"));
    CHECK_THAT (file.getFileName().toStdString(), ContainsSubstring ("Vox"));

    const std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (file.createInputStream().release(), true));
    REQUIRE (reader != nullptr);
    juce::AudioBuffer<float> audio ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);

    // Real cards play a block after it was made, which the engine allows for and this one doesn't do.
    const auto loudest = std::max_element (audio.getReadPointer (0), audio.getReadPointer (0) + audio.getNumSamples()) - audio.getReadPointer (0);
    CHECK ((double) loudest / rate == Approx (1.0 - blockSeconds).margin (0.0005));

    REQUIRE (session.undo());
    CHECK (audioclips::all (session.project()).empty());
    CHECK (file.existsAsFile());
}

TEST_CASE_METHOD (Fixture, "a loop of sound keeps the last time around, and the others as files", "[recording]")
{
    REQUIRE (inputs.arm (2, inputs.audioInputs().front().id));
    transport.setLoopRange ({ 0, 4 * beat });
    REQUIRE (recorder.start());
    play (4.0, {}, { 0.5, 3.0 });
    REQUIRE (stop().size() == 1);

    const auto clips = audioclips::all (session.project());
    REQUIRE (clips.size() == 1);
    CHECK (clips[0]->getPosition().getLength().inSeconds() == Approx (2.0).margin (0.02));
    CHECK (juce::File (projectFolder.getFile().getChildFile ("Recordings")).getNumberOfChildFiles (juce::File::findFiles) == 2);
}

TEST_CASE_METHOD (Fixture, "a recording that ends by itself is kept", "[recording]")
{
    REQUIRE (inputs.arm (1));
    REQUIRE (recorder.start());
    play (2.0, { { 0.5, 0.8, 60 } });
    session.project().edit().getTransport().stop (false, false);
    CHECK (stop().size() == 1);

    CHECK (notesOf (1).size() == 1);
    REQUIRE (session.undo());
    CHECK (patterns::all (session.project()).empty());
}

TEST_CASE_METHOD (Fixture, "a recording can be thrown away", "[recording]")
{
    REQUIRE (inputs.arm (1));
    const int revision = session.revision();
    REQUIRE (recorder.start());
    play (1.0, { { 0.2, 0.4, 60 } });
    recorder.discard();
    CHECK (stop().empty());
    CHECK (session.revision() == revision);
    CHECK (patterns::all (session.project()).empty());
    REQUIRE (session.undo());
    CHECK (session.project().tracks().empty());
}

TEST_CASE_METHOD (Fixture, "which tracks are ready to record isn't saved", "[recording]")
{
    REQUIRE (inputs.arm (1));
    CHECK (session.project().edit().state.getChildWithName (te::IDs::INPUTDEVICES).getNumChildren() > 0);
    const juce::TemporaryFile file (".daw");
    REQUIRE (projectfile::save (session.project(), file.getFile()));
    CHECK (! file.getFile().loadFileAsString().contains (te::IDs::INPUTDEVICES.toString()));
}

TEST_CASE_METHOD (Fixture, "keys on the screen are recorded too, and only ready tracks are", "[recording]")
{
    inputs.setKeyboardTrack (2);
    CHECK (! recorder.start());

    REQUIRE (inputs.arm (1));
    REQUIRE (recorder.start());
    play (0.5);
    inputs.noteOn (72, 100);
    play (0.5);
    inputs.noteOff (72);
    play (0.2);
    REQUIRE (stop().size() == 1);
    CHECK (notesOf (1).size() == 1);
    CHECK (notesOf (1)[0].pitch == 72);
}

TEST_CASE_METHOD (Fixture, "a loop can be as short as a bar of a fast beat", "[recording]")
{
    REQUIRE (inputs.arm (1));
    REQUIRE (inputs.arm (2, inputs.audioInputs().front().id));
    transport.setLoopRange ({ 0, 2 * beat });
    REQUIRE (recorder.start());
    play (2.6, { { 0.25, 0.35, 36 }, { 1.5, 1.6, 38 } }, { 0.2, 1.4 });
    CHECK (stop().size() == 2);

    const auto notes = notesOf (1);
    REQUIRE (notes.size() == 2);
    CHECK (beats (notes[0].start) == Approx (0.5).margin (0.06));
    CHECK (beats (notes[1].start) == Approx (1.0).margin (0.06));
    CHECK (audioclips::all (session.project()).size() == 1);
}

TEST_CASE_METHOD (Fixture, "stopping while the clicks before a recording count is no recording and no mistake", "[recording]")
{
    REQUIRE (inputs.arm (1));
    REQUIRE (inputs.arm (2, inputs.audioInputs().front().id));
    const int before = session.revision();
    REQUIRE (recorder.start (1));
    play (0.7);
    CHECK (stop().empty());
    CHECK (session.revision() == before);

    // The next one is where it should be.
    CHECK (transport.position() == 0);
    REQUIRE (recorder.start());
    play (2.0, {}, { 1.0 });
    REQUIRE (stop().size() == 1);
    const auto recorded = clips::all (session.project());
    REQUIRE (recorded.size() == 1);
    CHECK (beats (recorded[0].start) == Approx (0.0).margin (0.06));
    CHECK (beats (recorded[0].length) == Approx (4.0).margin (0.1));
}

TEST_CASE_METHOD (Fixture, "going to another place ends a recording, even before it has begun", "[recording]")
{
    REQUIRE (inputs.arm (2, inputs.audioInputs().front().id));

    for (const bool hasBegun : { false, true })
    {
        CAPTURE (hasBegun);
        moveTo (4 * beat);
        REQUIRE (recorder.start (1));
        play (hasBegun ? 4.0 : 1.0);
        transport.setPosition (2 * beat);
        CHECK_FALSE (recorder.isRecording());
        CHECK (transport.position() == 2 * beat);
        CHECK (stop().size() == (hasBegun ? 1 : 0));
        CHECK (clips::all (session.project()).size() == (hasBegun ? 1 : 0));
    }
}

TEST_CASE_METHOD (Fixture, "what was stopped before the sound card ran doesn't begin after all", "[recording]")
{
    REQUIRE (inputs.arm (2, inputs.audioInputs().front().id));
    REQUIRE (recorder.start (1));
    CHECK (stop().empty());
    play (0.5);
    CHECK_FALSE (session.project().edit().getTransport().getCurrentPlaybackContext()->isPlaying());
    CHECK (transport.position() == 0);
}

TEST_CASE_METHOD (Fixture, "the clicks before a recording aren't part of it", "[recording]")
{
    moveTo (0);

    // Made ready just before, as by the button; the engine learns of that later.
    REQUIRE (inputs.arm (2, inputs.audioInputs().front().id));
    REQUIRE (recorder.start (1));
    play (0.1);
    juce::Timer::callAfterDelay (50, [] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
    juce::MessageManager::getInstance()->runDispatchLoop();
    play (3.9, {}, { 2.65 });           // four beats count, after half a beat of silence
    REQUIRE (stop().size() == 1);

    const auto recorded = clips::all (session.project());
    REQUIRE (recorded.size() == 1);
    CHECK (beats (recorded[0].start) == Approx (0.0).margin (0.06));
    CHECK (beats (recorded[0].length) == Approx (3.5).margin (0.1));

    const auto audio = renderAudio (session.project(), { .to = 4.0 });
    const auto* samples = audio.getReadPointer (0);
    const auto loudest = std::max_element (samples, samples + audio.getNumSamples(), [] (float a, float b) { return std::abs (a) < std::abs (b); });
    CHECK ((double) (loudest - samples) / rate == Approx (0.5).margin (0.03));
}

TEST_CASE_METHOD (Fixture, "a sound card that changes ends a recording and keeps it", "[recording]")
{
    REQUIRE (inputs.arm (2, inputs.audioInputs().front().id));
    std::optional<recording::Recorder::Ending> why;
    std::size_t kept = 0;
    recorder.onEnded = [&] (Result<std::vector<Ref>> clips, recording::Recorder::Ending e) { why = e; kept = clips ? clips->size() : 0; };
    REQUIRE (recorder.start());
    play (2.0, {}, { 0.5 });

    card.prepareToPlay (48000, blockSize);
    engine->getDeviceManager().dispatchPendingUpdates();
    juce::Timer::callAfterDelay (50, [] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
    juce::MessageManager::getInstance()->runDispatchLoop();

    CHECK_FALSE (recorder.isRecording());
    CHECK_FALSE (transport.isPlaying());
    CHECK (why == recording::Recorder::Ending::soundCard);
    CHECK (kept == 1);
    const auto recorded = clips::all (session.project());
    REQUIRE (recorded.size() == 1);
    CHECK (beats (recorded[0].length) == Approx (4.0).margin (0.1));
}

TEST_CASE_METHOD (Fixture, "a song plays on when a keyboard is connected or the sound card changes", "[recording]")
{
    auto& devices = engine->getDeviceManager();
    const auto known = devices.getNumMidiInDevices();
    const auto letTimePass = [&]
    {
        for (int i = 0; i < 3; ++i)
        {
            juce::Thread::sleep (15);
            juce::Timer::callPendingTimersSynchronously();
        }
        settle();
    };

    moveTo (0);
    transport.play();
    play (1.0);
    REQUIRE (transport.isPlaying());

    REQUIRE (devices.createVirtualMidiDevice ("Keyboard").wasOk());
    letTimePass();
    REQUIRE (devices.getNumMidiInDevices() == known + 1);
    play (1.0);
    CHECK (transport.isPlaying());
    CHECK (beats (transport.position()) == Approx (4.0).margin (0.1));

    card.prepareToPlay (48000, blockSize);
    devices.dispatchPendingUpdates();
    letTimePass();
    play (2 * blockSeconds);
    CHECK (transport.isPlaying());
    CHECK (beats (transport.position()) == Approx (4.0).margin (0.1));
}

TEST_CASE_METHOD (Fixture, "a keyboard that is connected during a recording waits until it is over", "[recording]")
{
    auto& devices = engine->getDeviceManager();
    const auto known = devices.getNumMidiInDevices();
    REQUIRE (inputs.arm (2, inputs.audioInputs().front().id));
    REQUIRE (recorder.start());
    play (1.0, {}, { 0.5 });

    REQUIRE (devices.createVirtualMidiDevice ("Keyboard").wasOk());
    juce::Thread::sleep (10);
    juce::Timer::callPendingTimersSynchronously();
    play (1.0);
    CHECK (recorder.isRecording());
    CHECK (devices.getNumMidiInDevices() == known);
    CHECK (stop().size() == 1);

    juce::Thread::sleep (1010);
    juce::Timer::callPendingTimersSynchronously();
    CHECK (devices.getNumMidiInDevices() == known + 1);
}

TEST_CASE_METHOD (Fixture, "what a recording is for stays as it is until it is over", "[recording]")
{
    REQUIRE (inputs.arm (2, inputs.audioInputs().front().id));
    run ("track.group('Voices', [Vox]); t1.vol = -3");
    moveTo (4 * bar);
    REQUIRE (recorder.start());
    play (1.0, {}, { 0.5 });

    const auto errorFrom = [&] (const std::string& script) { const auto done = session.run (script, {}); return done ? std::string() : done.error().message; };
    CHECK_THAT (errorFrom ("track.delete(Vox)"), ContainsSubstring ("is being recorded"));
    CHECK_THAT (errorFrom ("track.delete(Voices)"), ContainsSubstring ("is being recorded"));
    for (auto* change : { "song.tempo = 60", "tempo.set(at=3, bpm=60)", "tempo.set(at=1, bpm=90)" }) CHECK_THAT (errorFrom (change), ContainsSubstring ("during a recording"));
    CHECK_FALSE (session.undo());
    CHECK_FALSE (session.redo());

    // Everything else can go on.
    run ("t1.vol = -6; clip.add(Keys, at=1, len=1bar, notes='C4@1'); track.delete(Keys)");
    CHECK (recorder.isRecording());
    play (1.0);
    REQUIRE (stop().size() == 1);
    CHECK (beats (clips::all (session.project()).front().start) == Approx (16.0).margin (0.06));
    REQUIRE (session.undo());
    run ("song.tempo = 60; track.delete(Voices)");
}

TEST_CASE_METHOD (Fixture, "stopping a recording goes back to where it began, as stopping does", "[recording][transport]")
{
    REQUIRE (inputs.arm (2, inputs.audioInputs().front().id));
    moveTo (bar);
    REQUIRE (recorder.start());
    play (1.0);
    stop();
    CHECK (transport.position() == bar);

    transport.setStaysWhereStopped (true);
    REQUIRE (recorder.start());
    play (1.0);
    stop();
    CHECK (beats (transport.position()) == Approx (6.0).margin (0.1));
}

TEST_CASE_METHOD (Fixture, "a recording that is thrown away leaves a sound that is tried and the redo steps alone", "[recording][trial]")
{
    REQUIRE (inputs.arm (2, inputs.audioInputs().front().id));
    run ("t1.vol = -3");
    REQUIRE (session.undo());
    REQUIRE (session.tryOut ({ 1, "Lead", "Keys" }, [] (commands::Transaction& t) -> Status
    {
        t.changed ({ Kind::track, 1 }, "name", "Keys", "Lead");
        t.project.track (1)->state.setProperty (te::IDs::name, "Lead", &t.project.undo());
        return Ok {};
    }));

    REQUIRE (recorder.start());
    play (1.0);
    recorder.discard();
    CHECK (session.project().nameOf ({ Kind::track, 1 }) == "Lead");
    REQUIRE (session.cancelTrial());
    CHECK (session.project().nameOf ({ Kind::track, 1 }) == "Keys");
    REQUIRE (session.redo());
    CHECK (session.project().nameOf ({ Kind::track, 1 }) == "Keys");
    CHECK_THAT (read ("t1.vol"), ContainsSubstring ("-3"));
}
