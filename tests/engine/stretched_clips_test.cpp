#include "commands/SessionFixture.h"
#include "dsp/DrumLoop.h"
#include "engine/StretchedClips.h"
#include "model/AudioClips.h"
#include "model/Clips.h"
#include <catch2/generators/catch_generators.hpp>

using namespace daw;

namespace
{
/** Drums whose hits are known, on a track, in a song that is a quarter slower. */
struct Fixture : test::SessionFixture
{
    dsp::test::DrumLoop loop = dsp::test::DrumLoop::make (2);         // at 44.1 kHz
    juce::TemporaryFile file { ".wav" };
    juce::File folder = engine->getPropertyStorage().getAppCacheFolder().getChildFile ("Stretched");
    static constexpr double longer = 1.25;

    Fixture()
    {
        for (auto& x : loop.audio) x *= 0.5f;                   // some hits are louder than a file can hold
        test::writeAudio (file.getFile(), loop.audio);
        const auto tempo = std::to_string (loop.beatsPerMinute);
        run ("song.tempo = " + std::to_string (loop.beatsPerMinute / longer) + "; t = track.add('Drums'); c = audio.add(t, '" + file.getFile().getFullPathName().toStdString() + "', at=1, tempo=" + tempo + "); c.loop = off");
    }

    te::WaveAudioClip& clip()       { return *clips::find (session.project(), 1).audio; }

    /** The file that plays in place of the clip's own once the song has been rendered. */
    juce::File fileKept()
    {
        renderAudio (session.project());
        const auto kept = StretchedClips (folder).find (clip(), true);
        REQUIRE (kept);
        return kept->file;
    }

    /** How loud it is just before the hits beside the hits, in dB, at the worst of them. */
    double smear (const juce::AudioBuffer<float>& audio, const std::function<double (double hit)>& placeOf)
    {
        const auto energy = [&] (const float* x, int length, double from, double to)
        {
            double sum = 1.0e-12;
            for (int i = std::max (0, (int) from); i < std::min (length, (int) to); ++i) sum += x[i] * x[i];
            return sum;
        };
        const auto before = [&] (const float* x, int length, double hit) { return 10.0 * std::log10 (energy (x, length, hit - 530, hit - 90) / energy (x, length, hit, hit + 441)); };

        double worst = -100;
        for (std::size_t i = 1; i < loop.hits.size(); ++i)
        {
            const double hit = (double) loop.hits[i], place = placeOf (hit);
            if (before (loop.audio.data(), (int) loop.audio.size(), hit) < -20 && place + 1000 < audio.getNumSamples())
                worst = std::max (worst, before (audio.getReadPointer (0), audio.getNumSamples(), place));
        }
        return worst;
    }
};
}

TEST_CASE_METHOD (Fixture, "stretched drums are as sharp in the song as in their file", "[stretch]")
{
    CHECK (smear (renderAudio (session.project()), [] (double hit) { return hit * longer; }) < -20);

    // From the middle of the song, and with the loop going round.
    run ("c1.loop = on; c1.len = 12bar");
    CHECK (smear (renderAudio (session.project()), [] (double hit) { return hit * longer; }) < -20);
}

TEST_CASE_METHOD (Fixture, "a stretched clip is kept as a file until it sounds different", "[stretch]")
{
    const auto first = fileKept();
    CHECK (first.isAChildOf (folder));

    // None of this changes how the file is stretched.
    run ("clip.move(c1, to=3); c1.gain = -6dB; c1.fadeIn = 20ms; clip.trim(c1, start=4)");
    CHECK (fileKept() == first);

    for (auto* change : { "c1.stretch = song", "c1.pitch = 1st", "song.tempo = 61bpm" })
    {
        run (change);
        CHECK (fileKept() != first);
        REQUIRE (session.undo());
        CHECK (fileKept() == first);
    }
}

TEST_CASE_METHOD (Fixture, "a clip that needs no stretching plays its own file", "[stretch]")
{
    run ("c1.tempo = 120bpm; song.tempo = 120bpm");
    const auto audio = renderAudio (session.project());
    float worst = 0;
    for (int i = 500; i < std::min (audio.getNumSamples(), (int) loop.audio.size()); ++i) worst = std::max (worst, std::abs (audio.getSample (0, i) - loop.audio[(std::size_t) i]));
    CHECK (worst < 0.001f);                             // after the short fade that every clip has
}

TEST_CASE_METHOD (Fixture, "playback changes to the stretched file as soon as there is one", "[stretch]")
{
    run ("c1.pitch = " + std::to_string ((juce::Random().nextInt (999) + 1) / 100.0));
    StretchedClips kept (folder);
    CHECK_FALSE (kept.find (clip(), false));
    for (int i = 0; i < 100 && ! kept.find (clip(), false); ++i) juce::Thread::sleep (100);
    const auto found = kept.find (clip(), false);
    REQUIRE (found);
    CHECK (found->file.existsAsFile());
}

TEST_CASE_METHOD (Fixture, "stretched drums stay sharp while the tempo of the song changes", "[stretch]")
{
    // The first bar at one speed and the rest at another: every hit is where the song has its beat.
    run ("tempo.set(at=2, bpm=" + std::to_string (loop.beatsPerMinute / 0.9) + ")");
    const double bar = 240.0 / loop.beatsPerMinute * 44100;
    CHECK (smear (renderAudio (session.project()), [&] (double hit) { return hit < bar ? hit * longer : bar * longer + (hit - bar) * 0.9; }) < -15);
}

TEST_CASE_METHOD (Fixture, "how a clip is stretched is found out, and can be chosen", "[stretch]")
{
    CHECK (contains (get ("c1.analysis"), ", drums"));
    CHECK (valueOf ("c1.stretch") == "auto");
    CHECK_FALSE (contains (get ("c1"), "stretch="));
    run ("c1.stretch = voice");
    CHECK (contains (get ("c1"), "stretch=voice"));
    REQUIRE (session.undo());
    CHECK (valueOf ("c1.stretch") == "auto");
    CHECK (contains (errorFrom ("c1.stretch = loud"), "auto, drums, voice, song"));
}

TEST_CASE_METHOD (Fixture, "clips that sound the same wait for one file", "[stretch]")
{
    run ("c1.pitch = " + std::to_string ((juce::Random().nextInt (999) + 1) / 100.0) + "; clip.copy(c1, to=9, times=3)");
    StretchedClips kept (folder);
    for (auto& c : clips::all (session.project())) CHECK_FALSE (kept.find (*c.audio, false));
    CHECK (kept.filesWaitedFor() == 1);

    // Another value takes the place of the first one, once no clip wants that any more.
    run ("c1.gain = -3dB; c1.stretch = song");
    kept.find (clip(), false);
    CHECK (kept.filesWaitedFor() == 2);
}

TEST_CASE_METHOD (Fixture, "a sample that isn't a number stays alone", "[stretch]")
{
    auto samples = loop.audio;
    samples[20000] = std::numeric_limits<float>::quiet_NaN();
    juce::TemporaryFile broken { ".wav" };
    {
        std::unique_ptr<juce::OutputStream> stream = broken.getFile().createOutputStream();
        const auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (1).withBitsPerSample (32)
                                                                                .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        const float* channel = samples.data();
        REQUIRE (writer->writeFromFloatArrays (&channel, 1, (int) samples.size()));
    }

    run ("clip.delete(c1); c = audio.add(t1, '" + broken.getFile().getFullPathName().toStdString() + "', at=1); c.pitch = 2; c.stretch = song");
    const auto audio = renderAudio (session.project());
    CHECK (audio.getRMSLevel (0, 40000, 40000) > 0.01f);
    int wrong = 0;
    for (int i = 0; i < audio.getNumSamples(); ++i) if (! std::isfinite (audio.getSample (0, i))) ++wrong;
    CHECK (wrong == 0);
}
