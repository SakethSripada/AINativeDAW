#include "PendingMessages.h"
#include "recording/Studio.h"

using namespace daw;

namespace
{
/** Plays, and keeps what comes out. */
struct Listening : test::Studio
{
    std::vector<float> heard;

    explicit Listening (const std::string& song)
    {
        run (song);
        run ("track.add('Quiet')");
        devices::waitForSamples (session.project().edit());
        settle();
        transport.play();
    }

    void hear (double seconds)
    {
        for (int i = 0; i < juce::roundToInt (seconds / blockSeconds); ++i)
        {
            juce::AudioBuffer<float> audio (2, blockSize);
            juce::MidiBuffer midi;
            audio.clear();
            card.processBlock (audio, midi);
            transport.update();
            heard.insert (heard.end(), audio.getReadPointer (0), audio.getReadPointer (0) + blockSize);
        }
    }

    void edit (const std::string& script)
    {
        run (script);
        transport.refreshLoop();
        settle();
    }

    float peak() const              { return heard.empty() ? 0.0f : *std::max_element (heard.begin(), heard.end()); }

    /** How sharply it bends anywhere from this sample on. A smooth sound hardly does, a click does. */
    float bend (std::size_t from, std::size_t to) const
    {
        float most = 0;
        for (auto i = std::max<std::size_t> (from, 3); i < std::min (to, heard.size()); ++i)
            most = std::max (most, std::abs (heard[i] - 3 * heard[i - 1] + 3 * heard[i - 2] - heard[i - 3]));
        return most;
    }
};

constexpr const char* chord = "device.add(Keys, 'wavetable'); clip.add(Keys, at=1, len=8bar, notes='[C4 E4 G4]@1:32')";
constexpr const char* sine = "d = device.add(Keys, 'wavetable'); device.set(d, 'filter1.on=On'); device.set(d, 'filter1.cutoff=300'); clip.add(Keys, at=1, len=8bar, notes='C3@1:32')";
}

TEST_CASE ("editing one track while the song plays doesn't touch the sound of the others", "[engine][playing]")
{
    const auto listen = [] (const std::string& script)
    {
        Listening song (chord);
        song.hear (0.3);
        if (! script.empty()) song.edit (script);
        song.hear (0.3);
        return song.heard;
    };

    const auto untouched = listen ({});
    REQUIRE (*std::max_element (untouched.begin(), untouched.end()) > 0.1f);

    for (const char* script : { "Quiet.name = 'Other'", "Quiet.vol = -3dB", "track.add('New')", "device.add(Quiet, 'eq')", "device.add(Quiet, 'reverb')",
                                "clip.add(Quiet, at=9, len=8bar, notes='C4@1')", "section.add(at=1, name='Intro')", "track.delete(Quiet)" })
    {
        INFO (script);
        CHECK (listen (script) == untouched);
    }
}

TEST_CASE ("a device with latency makes the other tracks later without a gap", "[engine][playing]")
{
    for (const char* script : { "device.add(Quiet, 'wavetable'); device.add(Quiet, 'limiter')", "device.add(Quiet, 'limiter')", "device.add(Quiet, 'limiter'); device.add(Quiet, 'limiter')" })
    {
        INFO (script);
        Listening song (sine);
        song.hear (0.4);
        const auto before = song.heard.size();
        song.edit (script);
        song.hear (0.3);
        const auto after = song.heard.size();
        REQUIRE (song.session.undo());
        song.settle();
        song.hear (0.3);

        // A cut in the sound would bend it by several times its height.
        CHECK (song.bend (before - 10, before + 9000) < 0.05f * song.peak());
        CHECK (song.bend (after - 10, after + 9000) < 0.05f * song.peak());
    }
}

TEST_CASE ("a script that fails halfway isn't heard", "[engine][playing]")
{
    const auto listen = [] (bool isFailing)
    {
        Listening song (chord);
        song.hear (0.3);

        if (isFailing)
        {
            REQUIRE_FALSE (song.session.run ("e = device.add(Keys, 'eq'); device.add(Keys, 'limiter'); Keys.vol = -20dB; device.set(e, 'nothing=1')", {}));
            song.settle();
        }

        song.hear (0.3);
        return song.heard;
    };

    CHECK (listen (true) == listen (false));
}

TEST_CASE ("an effect is put into a track that plays, and taken out, without a click", "[engine][playing]")
{
    for (const char* effect : { "eq", "limiter", "compressor", "saturator", "reverb", "multiband", "amp", "tape" })
    {
        INFO (effect);
        Listening song (sine);
        song.hear (0.4);
        const auto before = song.heard.size();
        song.edit ("device.add(Keys, '" + std::string (effect) + "')");
        song.hear (0.3);
        const auto after = song.heard.size();
        REQUIRE (song.session.undo());
        song.settle();
        song.hear (0.3);

        CHECK (song.bend (before - 10, before + 9000) < 0.05f * song.peak());
        CHECK (song.bend (after - 10, after + 9000) < 0.05f * song.peak());
    }
}

TEST_CASE ("every effect works from the first moment that a song plays", "[engine][playing]")
{
    Listening song ("device.add(Keys, 'wavetable'); clip.add(Keys, at=1, len=8bar, notes='[C2 C3 E3 G3 C4]@1:32'); l = device.add(master, 'limiter'); device.set(l, 'gain=18dB; ceiling=-12dB')");
    song.hear (0.5);
    float loudest = 0;
    for (float x : song.heard) loudest = std::max (loudest, std::abs (x));
    CHECK (loudest > juce::Decibels::decibelsToGain (-14.0f));
    CHECK (loudest <= juce::Decibels::decibelsToGain (-12.0f));
}

TEST_CASE ("audio doesn't click where the song starts, jumps or goes around its loop", "[engine][playing]")
{
    juce::TemporaryFile file (".wav");
    {
        juce::AudioBuffer<float> tone (2, 44100 * 10);
        for (int i = 0; i < tone.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) tone.setSample (c, i, 0.5f * std::sin ((float) i * 0.0157f));
        std::unique_ptr<juce::OutputStream> out = file.getFile().createOutputStream();
        juce::WavAudioFormat format;
        auto writer = format.createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (2).withBitsPerSample (24));
        REQUIRE (writer->writeFromAudioSampleBuffer (tone, 0, tone.getNumSamples()));
    }

    using test::beat;
    const auto path = file.getFile().getFullPathName().toStdString();
    Listening song ("t = track.add('Tone'); c = audio.add(t, '" + path + "', at=2); c.follow = off");

    // The file is opened on another thread.
    song.transport.setPosition (4 * beat);
    for (int i = 0; i < 100 && song.peak() < 0.3f; ++i) { song.hear (0.05); juce::Thread::sleep (10); }
    REQUIRE (song.peak() > 0.3f);

    const auto after = [&] (const char* what, const std::function<void()>& change)
    {
        INFO (what);
        const auto at = song.heard.size();
        change();
        song.settle();
        song.hear (0.4);
        CHECK (song.bend (at, song.heard.size()) < 0.05f * song.peak());     // a cut would bend it by several times its height
    };

    after ("into the clip", [&] { song.transport.setPosition (4 * beat + 333); });
    after ("to another place", [&] { song.transport.setPosition (7 * beat + 777); });
    after ("stop", [&] { song.transport.stop(); });
    after ("start", [&] { song.transport.play(); });
    after ("a loop within the clip", [&] { song.transport.setLoopRange ({ 5 * beat, 5 * beat + beat / 2 }); song.transport.setLooping (true); song.transport.setPosition (5 * beat); });
    after ("a loop that leaves the clip", [&] { song.transport.setLoopRange ({ 4 * beat - beat / 4, 4 * beat + beat / 3 }); song.transport.setPosition (4 * beat); });
    after ("mute", [&] { song.run ("Tone.mute = true"); });
    after ("unmute", [&] { song.run ("Tone.mute = false"); });
    after ("another level", [&] { song.run ("c1.gain = -12dB"); });
    after ("a plugin comes", [&] { song.edit ("device.add(Tone, 'eq')"); });
}

TEST_CASE ("a setting that needs a device prepared again is changed without a click", "[engine][playing]")
{
    for (const auto& [effect, setting] : { std::pair ("limiter", "lookahead = 5"), std::pair ("eq", "phase = 'Linear phase'"), std::pair ("tune", "range = 'High Voice'"), std::pair ("modulation", "throughZero = on") })
    {
        INFO (effect << " " << setting);
        Listening song (sine);
        song.edit ("e = device.add(Keys, '" + std::string (effect) + "')");
        song.hear (0.4);
        const auto before = song.heard.size();
        song.edit ("d2." + std::string (setting));

        for (int i = 0; i < 20; ++i)
        {
            song.hear (0.02);
            test::handleMessagesFor (6);
            song.settle();
        }

        CHECK (song.bend (before - 10, song.heard.size()) < 0.05f * song.peak());
    }
}
