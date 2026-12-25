#pragma once

#include "EngineFixture.h"
#include "commands/Query.h"
#include "engine/ProjectFile.h"
#include "engine/Transport.h"
#include "model/AudioClips.h"
#include "model/Patterns.h"
#include "recording/Recorder.h"
#include <catch2/catch_approx.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

namespace daw::test
{
inline constexpr notation::Ticks beat = notation::ticksPerBeat, bar = 4 * beat;

/** A sound card that runs when it is told to. 120 bpm, so a bar is 2 seconds. */
struct Studio : EngineFixture
{
    static constexpr int blockSize = 512;
    static constexpr double rate = 44100, blockSeconds = blockSize / rate;

    juce::TemporaryFile projectFolder;
    te::HostedAudioDeviceInterface& card = open();
    commands::Session session { newProject() };
    recording::Inputs inputs { session.project() };
    Transport transport { session.project() };
    recording::Recorder recorder { session, transport, inputs };

    Studio()
    {
        const auto file = projectFolder.getFile().getChildFile ("Song.daw");
        session.project().edit().editFileRetriever = [file] { return file; };
        run ("track.add('Keys'); track.add('Vox')");
    }

    ~Studio() { projectFolder.getFile().deleteRecursively(); }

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

        // With new settings the engine chooses its first MIDI devices, and makes all of them again a little later, which
        // waits for a recording to end. It is over before the tests begin.
        for (int i = 0; i < 3; ++i)
        {
            juce::Thread::sleep (15);
            juce::Timer::callPendingTimersSynchronously();
        }

        return hosted;
    }

    /** Lets time pass. The clicks and notes happen at these times, in seconds from now. */
    struct Press { double from, to; int pitch; };

    void play (double seconds, const std::vector<Press>& presses = {}, const std::vector<double>& clicks = {})
    {
        int block = 0;
        const auto isIn = [] (double time, int block) { return time >= block * blockSeconds && time < (block + 1) * blockSeconds; };
        const auto sampleIn = [] (double time, int block) { return juce::jlimit (0, blockSize - 1, (int) ((time - block * blockSeconds) * rate)); };

        for (owed += seconds; owed > 0.5 * blockSeconds; owed -= blockSeconds)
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
            transport.update();
            ++block;
        }
    }

    /** Moves the playhead while the sound card runs, as it always does. */
    void moveTo (notation::Ticks position)
    {
        transport.setPosition (position);
        play (2 * blockSeconds);
        owed = 0;
    }

    /** What the engine puts off, such as playing what has changed. */
    void settle()               { session.project().edit().dispatchPendingUpdatesSynchronously(); }

    double owed = 0;            // of the time that was asked for, because it passes in blocks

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
