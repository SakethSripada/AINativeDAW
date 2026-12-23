#include "EngineFixture.h"
#include "commands/Query.h"
#include "engine/ProjectFile.h"
#include "model/AudioClips.h"
#include "model/Patterns.h"
#include "recording/Recorder.h"
#include <catch2/catch_approx.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

using namespace daw;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;

namespace
{
/** A sound card that runs when it is told to. 120 bpm, so a bar is 2 seconds. */
struct Fixture : test::EngineFixture
{
    static constexpr int blockSize = 512;
    static constexpr double rate = 44100, blockSeconds = blockSize / rate;

    juce::TemporaryFile projectFolder;
    te::HostedAudioDeviceInterface& card = open();
    commands::Session session { newProject() };
    recording::Inputs inputs { session.project() };
    recording::Recorder recorder { session, inputs };
    te::TransportControl& transport { session.project().edit().getTransport() };

    Fixture()
    {
        const auto file = projectFolder.getFile().getChildFile ("Song.daw");
        session.project().edit().editFileRetriever = [file] { return file; };
        run ("track.add('Keys'); track.add('Vox')");
    }

    ~Fixture() { projectFolder.getFile().deleteRecursively(); }

    te::HostedAudioDeviceInterface& open()
    {
        auto& devices = engine->getDeviceManager();
        devices.setCpuLimitBeforeMuting (1000.0);       // blocks come faster than real time
        te::HostedAudioDeviceInterface::Parameters p;
        p.sampleRate = rate;
        p.blockSize = blockSize;
        auto& hosted = devices.getHostedAudioDeviceInterface();
        hosted.initialise (p);
        hosted.prepareToPlay (rate, blockSize);
        devices.dispatchPendingUpdates();
        return hosted;
    }

    /** Lets time pass. The clicks and notes happen at these times, in seconds from now. */
    struct Press { double from, to; int pitch; };

    void play (double seconds, const std::vector<Press>& presses = {}, const std::vector<double>& clicks = {})
    {
        const auto isIn = [] (double time, int block) { return time >= block * blockSeconds && time < (block + 1) * blockSeconds; };
        const auto sampleIn = [] (double time, int block) { return juce::jlimit (0, blockSize - 1, (int) ((time - block * blockSeconds) * rate)); };

        for (int block = 0; block < seconds / blockSeconds; ++block)
        {
            juce::AudioBuffer<float> audio (2, blockSize);
            juce::MidiBuffer midi;
            audio.clear();
            for (auto time : clicks) if (isIn (time, block)) audio.setSample (0, sampleIn (time, block), 0.9f);

            for (auto& p : presses)
            {
                if (isIn (p.from, block)) inputs.noteOn (p.pitch, 90);
                if (isIn (p.to, block))   inputs.noteOff (p.pitch);
            }

            card.processBlock (audio, midi);
        }
    }

    void run (const std::string& script)
    {
        const auto outcome = session.run (script, {});
        if (! outcome) FAIL (outcome.error().message);
    }

    std::string read (const std::string& query)
    {
        const auto text = commands::read (session, query);
        return text ? text->substr (text->find ('\n') + 1) : "error: " + text.error().message;
    }

    std::vector<Ref> stop()
    {
        const auto clips = recorder.stop();
        if (! clips) FAIL (clips.error().message);
        return *clips;
    }

    std::vector<notation::Note> notesOf (int pattern, int track = 1)
    {
        return patterns::notesIn (session.project(), patterns::find (session.project(), pattern))[track];
    }

    static double beats (notation::Ticks t) { return notation::toBeats (t); }
};
}

TEST_CASE_METHOD (Fixture, "played notes become a pattern of whole bars", "[recording]")
{
    REQUIRE (inputs.arm (1));
    transport.setPosition (te::TimePosition::fromSeconds (2.0));
    REQUIRE (recorder.start());
    play (3.0, { { 0.5, 1.0, 60 }, { 2.5, 2.9, 64 } });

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
    transport.setLoopRange ({ te::TimePosition(), te::TimePosition::fromSeconds (2.0) });
    transport.looping = true;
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
    transport.setPosition (te::TimePosition::fromSeconds (1.0));
    REQUIRE (recorder.start());
    play (2.0, {}, { 1.0 });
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
    transport.setLoopRange ({ te::TimePosition(), te::TimePosition::fromSeconds (2.0) });
    transport.looping = true;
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
    transport.stop (false, false);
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
    transport.setLoopRange ({ te::TimePosition(), te::TimePosition::fromSeconds (1.0) });
    transport.looping = true;
    REQUIRE (recorder.start());
    play (2.6, { { 0.25, 0.35, 36 }, { 1.5, 1.6, 38 } }, { 0.2, 1.4 });
    CHECK (stop().size() == 2);

    const auto notes = notesOf (1);
    REQUIRE (notes.size() == 2);
    CHECK (beats (notes[0].start) == Approx (0.5).margin (0.06));
    CHECK (beats (notes[1].start) == Approx (1.0).margin (0.06));
    CHECK (audioclips::all (session.project()).size() == 1);
}
