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

    float peak() const              { return *std::max_element (heard.begin(), heard.end()); }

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
