#include "audio/Mp3Format.h"
#include "commands/SessionFixture.h"
#include "dsp/dynamics/LoudnessMeter.h"
#include "engine/Export.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;

namespace
{
struct Fixture : test::SessionFixture
{
    juce::File folder = juce::File::createTempFile ("export");

    Fixture()       { folder.createDirectory(); }
    ~Fixture()      { folder.deleteRecursively(); }

    /** A sample that holds one value, and the script that puts it on the first beat of a track. */
    std::string hit (const std::string& variable, const std::string& track, float value, int numSamples)
    {
        const auto file = folder.getChildFile (juce::File::createLegalFileName (juce::String (track) + ".wav"));
        test::writeConstant (file, value, numSamples);
        return variable + " = track.add('" + track + "'); " + variable + "s = device.add(" + variable + ", 'sampler'); " + variable + "s.velocity = 0%; "
                + variable + "s.sample = '" + file.getFullPathName().toStdString() + "'; clip.add(" + variable + ", at=1, len=1bar, notes='1')\n";
    }

    ExportOptions optionsFor (const char* name)
    {
        ExportOptions options;
        options.file = folder.getChildFile (name);
        return options;
    }

    std::vector<juce::File> render (const ExportOptions& options)
    {
        const auto job = Export::create (session.project(), options);
        if (! job) FAIL (job.error().message);
        const auto status = (*job)->renderNow();
        if (! status) FAIL (status.error().message);
        CHECK ((*job)->progress() == Approx (1.0f));
        return (*job)->files();
    }

    static juce::AudioBuffer<float> load (const juce::File& file)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        REQUIRE (reader != nullptr);
        juce::AudioBuffer<float> audio (2, (int) reader->lengthInSamples);
        reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
        return audio;
    }

    std::string errorFor (const ExportOptions& options)
    {
        const auto job = Export::create (session.project(), options);
        REQUIRE (! job);
        return job.error().message;
    }
};

constexpr int bar = 2 * 48000;      // at 120 bpm
}

TEST_CASE_METHOD (Fixture, "a song exports with its master devices and tail", "[export]")
{
    run (hit ("k", "Kick", 0.5f, 3 * 44100) + "u = device.add(master, 'utility'); u.gain = -6.0206dB");
    const auto files = render (optionsFor ("out/song.wav"));
    REQUIRE (files == std::vector { folder.getChildFile ("out/song.wav") });

    const auto audio = load (files.front());
    CHECK (audio.getSample (0, 10000) == Approx (0.25f).margin (0.005));
    CHECK (audio.getSample (1, bar + 10000) == Approx (0.25f).margin (0.005));      // past the clip's end, still ringing
    CHECK (audio.getNumSamples() >= 3 * 48000);
    CHECK (audio.getNumSamples() < 5 * 48000);
    CHECK (folder.getChildFile ("out").getNumberOfChildFiles (juce::File::findFiles) == 1);
}

TEST_CASE_METHOD (Fixture, "an export can stop where the range does, or wrap what rings on", "[export]")
{
    run (hit ("k", "Kick", 0.25f, 3 * 44100) + "clip.add(k, at=2, len=1bar, notes='1')");       // the second bar must not be heard
    auto options = optionsFor ("cut.wav");
    options.range = { 0, 4 * notation::ticksPerBeat };
    options.ending = ExportOptions::Ending::cut;
    const auto cut = load (render (options).front());
    CHECK (cut.getNumSamples() == bar);
    CHECK (cut.getSample (0, 20000) == Approx (0.25f).margin (0.005));

    options.file = folder.getChildFile ("loop.wav");
    options.ending = ExportOptions::Ending::wrap;
    const auto loop = load (render (options).front());
    CHECK (loop.getNumSamples() == bar);
    CHECK (loop.getSample (0, 20000) == Approx (0.5f).margin (0.01));       // its own start and the third second
    CHECK (loop.getSample (0, 70000) == Approx (0.25f).margin (0.005));
}

TEST_CASE_METHOD (Fixture, "files of tracks are equally long and add up to the mix", "[export]")
{
    run (hit ("k", "Kick", 0.2f, 44100) + hit ("b", "Bass/Sub", 0.1f, 5 * 44100) + hit ("m", "Muted", 0.4f, 44100)
         + "g = track.group('Low', [k, b]); g.vol = -6.0206dB; m.mute = true; track.add('Empty');"
           "r = track.add('Return'); send.add(b, to=r, level=-6.0206dB)");

    auto options = optionsFor ("song.wav");
    options.files = ExportOptions::Files::both;
    const auto files = render (options);

    std::vector<juce::String> names;
    for (auto& file : files) names.push_back (file.getRelativePathFrom (folder).replaceCharacter ('\\', '/'));
    REQUIRE (names == std::vector<juce::String> { "song.wav", "song tracks/01 Kick.wav", "song tracks/02 BassSub.wav", "song tracks/04 Return.wav" });

    const auto mix = load (files[0]);
    const auto kick = load (files[1]), bass = load (files[2]), wet = load (files[3]);
    for (auto* track : { &kick, &bass, &wet }) CHECK (track->getNumSamples() == mix.getNumSamples());

    CHECK (kick.getSample (0, 20000) == Approx (0.1f).margin (0.002));       // the group's fader is in it
    CHECK (bass.getSample (0, 20000) == Approx (0.05f).margin (0.002));
    for (int i : { 20000, 100000, 200000 })
        CHECK (kick.getSample (0, i) + bass.getSample (0, i) + wet.getSample (0, i) == Approx (mix.getSample (0, i)).margin (0.001));

    // A second time, nothing of the first is touched.
    options.files = ExportOptions::Files::tracks;
    const auto again = render (options);
    REQUIRE (again.size() == 3);
    CHECK (again.front().getParentDirectory() != files[1].getParentDirectory());
    CHECK (files[1].existsAsFile());
}

TEST_CASE_METHOD (Fixture, "a track's file has what feeds it in the mix, unheard", "[export]")
{
    // The kick ducks the bass in the same group, and the group sends to a track outside it.
    run (hit ("k", "Kick", 0.8f, 3 * 44100) + hit ("b", "Bass", 0.2f, 3 * 44100)
         + "c = device.add(b, 'compressor'); c.threshold = -30dB; c.ratio = 10; c.sidechain = k; g = track.group('Low', [k, b]);"
           "r = track.add('Return'); send.add(g, to=r, level=-6.0206dB)");

    auto options = optionsFor ("song.wav");
    options.files = ExportOptions::Files::both;
    options.bitDepth = 32;
    const auto files = render (options);
    REQUIRE (files.size() == 4);
    const auto mix = load (files[0]), kick = load (files[1]), bass = load (files[2]), wet = load (files[3]);

    constexpr int i = 60000;
    CHECK (kick.getSample (0, i) == Approx (0.8f).margin (0.01));
    CHECK (bass.getSample (0, i) < 0.1f);                                       // or it isn't ducked
    CHECK (wet.getSample (0, i) == Approx (0.5f * (kick.getSample (0, i) + bass.getSample (0, i))).margin (0.005));
    CHECK (kick.getSample (0, i) + bass.getSample (0, i) + wet.getSample (0, i) == Approx (mix.getSample (0, i)).margin (0.005));
}

TEST_CASE_METHOD (Fixture, "a mix can be brought to a true peak or a loudness, and says what peaks keep it from", "[export]")
{
    run ("t = track.add('Tone'); device.add(t, 'wavetable'); t.vol = -20; clip.add(t, at=1, len=2bar, notes='C3@1:4 E3@1:4 | G3@1:4 C4@1:4')");
    auto options = optionsFor ("level.wav");
    const auto exported = [&]
    {
        auto job = Export::create (session.project(), options);
        REQUIRE (job);
        REQUIRE ((*job)->renderNow());
        const auto reading = rendered::measure (options.file);
        REQUIRE (reading);
        CHECK ((*job)->clipped().empty());
        CHECK (juce::Decibels::gainToDecibels (reading->peak) < -0.9f);
        REQUIRE ((*job)->loudness());
        CHECK (*(*job)->loudness() == Approx (rendered::loudnessAt (options.file, 1)).margin (0.1));
        return std::tuple ((*job)->missingLoudness(), *reading, *(*job)->loudness());
    };

    options.level = ExportOptions::Level::fullPeak;
    CHECK (juce::Decibels::gainToDecibels (std::get<1> (exported()).peak) == Approx (-1.0f).margin (0.1));

    options.level = ExportOptions::Level::loudness;
    for (const float wanted : { -23.0f, -18.0f })
    {
        options.loudness = wanted;
        const auto [missing, reading, loudness] = exported();
        CHECK (missing == 0.0f);
        CHECK (loudness == Approx (wanted).margin (0.1));
    }

    // Single hits have high peaks for how loud they are, and nothing holds them down here.
    run ("t1.mute = on; k = track.add('Kick'); device.add(k, 'drum', preset='Clean Kick'); clip.add(k, at=1, len=2bar, notes='1 | 1')");
    options.loudness = -9.0f;
    const auto [missing, reading, loudness] = exported();
    CHECK (missing > 1.0f);
    CHECK (juce::Decibels::gainToDecibels (reading.peak) == Approx (-1.0f).margin (0.1));
    CHECK (loudness + missing == Approx (-9.0f).margin (0.15));

    // Tracks are turned by the same amount as the mix.
    options.loudness = -23.0f;
    options.files = ExportOptions::Files::both;
    const auto files = render (options);
    REQUIRE (files.size() == 2);
    const auto mix = load (files[0]), kick = load (files[1]);
    CHECK (kick.getMagnitude (0, kick.getNumSamples()) == Approx (mix.getMagnitude (0, mix.getNumSamples())).epsilon (0.001));
}

TEST_CASE_METHOD (Fixture, "an export says what it had to cut off, and can keep below it", "[export]")
{
    // Two hits at half scale, 6 dB up, and as much again by the fader of the master.
    run (hit ("k", "Kick", 0.5f, 4410) + "clip.add(k, at=2, len=1bar, notes='1')\nu = device.add(master, 'utility'); u.gain = 8.3206dB");
    auto options = optionsFor ("over.wav");
    const auto exported = [&]
    {
        auto job = Export::create (session.project(), options);
        REQUIRE (job);
        REQUIRE ((*job)->renderNow());
        return std::move (*job);
    };

    for (int bits : { 16, 24 })
    {
        options.bitDepth = bits;
        const auto job = exported();
        REQUIRE (job->clipped().size() == 1);
        CHECK (job->clipped()[0].file == options.file);
        CHECK (job->clipped()[0].over == Approx (2.3f).margin (0.1));
        CHECK (job->clipped()[0].places == 2);
        CHECK (job->seconds() == Approx (load (options.file).getNumSamples() / 48000.0));
    }

    options.level = ExportOptions::Level::headroom;
    CHECK (exported()->clipped().empty());
    CHECK (juce::Decibels::gainToDecibels (load (options.file).getMagnitude (0, 0, bar)) == Approx (-1.0f).margin (0.1));

    options.level = ExportOptions::Level::asMixed;
    options.bitDepth = 32;
    CHECK (exported()->clipped().empty());
    CHECK (load (options.file).getMagnitude (0, 0, bar) > 1.2f);

    // What is quiet enough stays as it is.
    run (session.project().devicesOn ({ Kind::master }).empty() ? "" : Ref { Kind::device, Project::numberOf (session.project().devicesOn ({ Kind::master })[0]->state) }.toString() + ".gain = -6.0206dB");
    options.level = ExportOptions::Level::headroom;
    CHECK (exported()->clipped().empty());
    CHECK (load (options.file).getMagnitude (0, 0, bar) == Approx (0.25f).margin (0.01));

    // A track by itself can clip where the mix doesn't.
    run ("v = device.add(t1, 'utility'); v.gain = 9dB; master.vol = -20");
    options.level = ExportOptions::Level::asMixed;
    options.bitDepth = 24;
    options.files = ExportOptions::Files::both;
    const auto both = exported();
    REQUIRE (both->clipped().size() == 1);
    CHECK (both->clipped()[0].file == both->files()[1]);
    CHECK (both->progress() == Approx (1.0f));
}

TEST_CASE_METHOD (Fixture, "peaks between the samples count, and are kept below too", "[export]")
{
    // A sine at a quarter of the sample rate, whose samples all miss its top by 3 dB.
    const auto file = folder.getChildFile ("between.wav");
    std::vector<float> samples (96000);
    for (std::size_t i = 0; i < samples.size(); ++i) samples[i] = 0.8f * (i % 4 < 2 ? 1.0f : -1.0f);
    test::writeAudio (file, samples);
    run ("t = track.add('Sine'); audio.add(t, '" + file.getFullPathName().toStdString() + "', at=1)");
    auto options = optionsFor ("between-out.wav");
    options.sampleRate = 44100;                         // as in the file, so that the samples stay where they are
    options.range = { 0, notation::ticksPerBeat };
    options.ending = ExportOptions::Ending::cut;

    const auto exported = [&]
    {
        auto job = Export::create (session.project(), options);
        REQUIRE (job);
        REQUIRE ((*job)->renderNow());
        return std::move (*job);
    };

    const auto job = exported();
    CHECK (load (options.file).getMagnitude (0, 5000, 5000) < 0.9f);
    REQUIRE (job->clipped().size() == 1);
    CHECK (job->clipped()[0].over == Approx (20 * std::log10 (0.8 * std::sqrt (2.0))).margin (0.1));
    CHECK (job->clipped()[0].places == 1);

    options.level = ExportOptions::Level::headroom;
    CHECK (exported()->clipped().empty());
    const auto reading = rendered::measure (options.file);
    REQUIRE (reading);
    CHECK (juce::Decibels::gainToDecibels (reading->peak) == Approx (-1.0f).margin (0.1));
}

TEST_CASE_METHOD (Fixture, "the mix without its tracks is silence, also when all are turned down", "[export]")
{
    run ("song.tempo = 120\n"
         "a = track.add('Keys'); device.add(a, 'wavetable'); clip.add(a, at=1, len=2bar, notes='C3@1:2 E3@3:2 | G3@1:2 C4@3:2')\n"
         "b = track.add('Bass'); device.add(b, 'bass808'); clip.add(b, at=1, len=2bar, notes='C2@1:1 C2@3:1 | G1@1:2')\n"
         "c = track.add('Kick'); device.add(c, 'drum', preset='Clean Kick'); clip.add(c, at=1, len=2bar, notes='1 2 3 4 | 1 2 3 4')\n"
         "g = track.group('Low', [b, c]); g.vol = -3; g.pan = 10; device.add(g, 'eq')\n"
         "r = track.add('Room'); device.add(r, 'reverb'); e = track.add('Echo'); device.add(e, 'delay')\n"
         "send.add(a, to=r, level=-6); send.add(b, to=r, level=-12); send.add(g, to=e, level=-9); send.add(r, to=e, level=-12, pre=on)\n"
         "a.vol = 2; a.pan = -30; c.vol = 6");

    auto options = optionsFor ("song.wav");
    options.files = ExportOptions::Files::both;
    options.bitDepth = 24;
    options.ending = ExportOptions::Ending::ring;

    for (auto level : { ExportOptions::Level::headroom, ExportOptions::Level::asMixed })
    {
        INFO ((int) level);
        options.level = level;
        options.bitDepth = level == ExportOptions::Level::asMixed ? 32 : 24;        // which cuts nothing off
        const auto files = render (options);
        REQUIRE (files.size() == 6);
        auto left = load (files[0]);
        const float loudness = left.getMagnitude (0, left.getNumSamples());
        CHECK (loudness > 0.2f);

        for (std::size_t i = 1; i < files.size(); ++i)
        {
            const auto track = load (files[i]);
            CHECK (track.getMagnitude (0, track.getNumSamples()) > 0.001f);
            REQUIRE (track.getNumSamples() == left.getNumSamples());
            for (int c = 0; c < 2; ++c) left.addFrom (c, 0, track, c, 0, left.getNumSamples(), -1.0f);
        }

        CHECK (juce::Decibels::gainToDecibels (left.getMagnitude (0, left.getNumSamples()) / loudness) < -90.0f);
    }
}

TEST_CASE_METHOD (Fixture, "a soloed return plays what is sent to it and nothing else", "[export][solo]")
{
    run (hit ("a", "Keys", 0.5f, 3 * 44100) + hit ("b", "Bass", 0.2f, 3 * 44100)
         + "r = track.add('Room'); e = track.add('Echo'); send.add(a, to=r, level=-6.0206dB); send.add(a, to=e, level=0); send.add(b, to=e, level=0)");
    auto options = optionsFor ("solo.wav");
    options.bitDepth = 32;
    const auto level = [&] (const std::string& script)
    {
        run (script);
        const auto audio = load (render (options).front());
        return audio.getSample (0, 30000);
    };

    CHECK (level ("t3.solo = on") == Approx (0.25f).margin (0.005));                // the room, without the keys and the echo
    CHECK (level ("t4.solo = on; t3.solo = off") == Approx (0.7f).margin (0.005));
    CHECK (level ("t1.mute = on") == Approx (0.2f).margin (0.005));                 // what is muted sends nothing
    CHECK (level ("t1.mute = off; t4.solo = off; t2.solo = on") == Approx (0.4f).margin (0.005));      // a track keeps its returns
}

TEST_CASE_METHOD (Fixture, "a group of returns can be soloed, and files for tracks still add up to that", "[export][solo]")
{
    run (hit ("a", "Keys", 0.5f, 3 * 44100)
         + "r = track.add('Room'); e = track.add('Echo'); send.add(a, to=r, level=-6.0206dB); send.add(a, to=e, level=0); g = track.group('FX', [r]); g.solo = on");
    auto options = optionsFor ("solo.wav");
    options.bitDepth = 32;
    options.files = ExportOptions::Files::both;
    const auto files = render (options);
    REQUIRE (files.size() == 2);                    // the echo isn't heard, so it has no file
    CHECK (load (files[0]).getSample (0, 30000) == Approx (0.25f).margin (0.005));
    CHECK (load (files[1]).getSample (0, 30000) == Approx (0.25f).margin (0.005));
}

TEST_CASE_METHOD (Fixture, "what a follower listens to works behind a solo, but not while it is muted", "[export][solo]")
{
    run (hit ("a", "Kick", 0.5f, 3 * 44100) + hit ("b", "Pad", 0.2f, 3 * 44100)
         + "u = device.add(b, 'utility'); f = mod.add(b, follower); f.source = a; mod.route(f, u.gain, -50%); b.solo = on");
    auto options = optionsFor ("followed.wav");
    options.bitDepth = 32;
    CHECK (std::abs (load (render (options).front()).getSample (0, 60000)) < 0.15f);
    run ("t1.mute = on");
    CHECK (load (render (options).front()).getSample (0, 60000) == Approx (0.2f).margin (0.005));
}

TEST_CASE_METHOD (Fixture, "an export says when there was no loudness to go by", "[export]")
{
    run (hit ("a", "Click", 0.1f, 8000));
    auto options = optionsFor ("short.wav");
    options.level = ExportOptions::Level::loudness;
    options.ending = ExportOptions::Ending::cut;
    options.range = { 0, session.project().ticksPerBar() / 8 };
    const auto job = Export::create (session.project(), options);
    REQUIRE (job);
    REQUIRE ((*job)->renderNow());
    CHECK ((*job)->lacksLoudness());
    CHECK_FALSE ((*job)->loudness());
}

TEST_CASE_METHOD (Fixture, "a canceled export leaves nothing behind", "[export]")
{
    run (hit ("k", "Kick", 0.5f, 44100));
    auto options = optionsFor ("out/song.wav");
    options.files = ExportOptions::Files::both;
    options.file.getParentDirectory().createDirectory();
    options.file.replaceWithText ("the version before");

    const auto job = Export::create (session.project(), options);
    REQUIRE (job);
    (*job)->cancel();
    CHECK ((*job)->renderNow().error().message == "canceled");
    CHECK (options.file.loadFileAsString() == "the version before");
    CHECK (options.file.getParentDirectory().getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 1);
}

TEST_CASE_METHOD (Fixture, "exports that can't work say why", "[export]")
{
    CHECK (contains (errorFor (optionsFor ("song.wav")), "nothing in the song"));

    run (hit ("k", "Kick", 0.5f, 100));
    folder.getChildFile ("Kick.wav").deleteFile();
    CHECK (contains (errorFor (optionsFor ("song.wav")), "Kick.wav is missing"));
    CHECK (contains (errorFor (optionsFor ("song.xyz")), "must end in"));

    auto options = optionsFor ("song.flac");
    options.bitDepth = 32;
    CHECK (contains (errorFor (options), "can't store 32 bits"));

    options = optionsFor ("song.mp3");
    options.sampleRate = 96000;
    CHECK (contains (errorFor (options), "32000, 44100, 48000 Hz"));
    options.sampleRate = 48000;
    options.bitRate = 300;
    CHECK (contains (errorFor (options), "128, 192, 256, 320"));
}

TEST_CASE_METHOD (Fixture, "an MP3 sounds like the mix, has its bit rate and tells players its length", "[export]")
{
    run ("p = track.add('Pad'); s = device.add(p, 'synth'); clip.add(p, at=1, len=2bar, notes='C4@1:8 E4@1:8 G4@2:7')");
    auto options = optionsFor ("song.wav");
    options.ending = ExportOptions::Ending::cut;
    options.bitDepth = 32;
    const auto wav = load (render (options).front());

    for (int bitRate : Mp3Format::bitRates)
    {
        INFO (bitRate);
        options.file = folder.getChildFile (juce::String (bitRate) + ".mp3");
        options.bitRate = bitRate;
        const auto file = render (options).front();
        CHECK ((double) file.getSize() == Approx (bitRate * 125.0 * wav.getNumSamples() / 48000).epsilon (0.03));

        juce::MemoryBlock bytes;
        REQUIRE (file.loadFileAsData (bytes));
        const std::string_view head (static_cast<const char*> (bytes.getData()), 400);
        CHECK (head.find ("Info") != head.npos);
        CHECK (head.find ("LAME") != head.npos);

        // Coding shifts it by a fixed time, which that frame tells players to leave out.
        juce::MP3AudioFormat format;
        const std::unique_ptr<juce::AudioFormatReader> reader (format.createReaderFor (file.createInputStream().release(), true));
        REQUIRE (reader != nullptr);
        CHECK (reader->sampleRate == 48000);
        juce::AudioBuffer<float> mp3 (2, wav.getNumSamples());
        reader->read (&mp3, 0, mp3.getNumSamples(), 0, true, true);

        double closest = 1;
        for (int shift = 0; shift < 3000; ++shift)
        {
            double error = 0, power = 0;
            for (int i = 48000; i < 56000; ++i)
            {
                error += std::pow (mp3.getSample (0, i + shift) - wav.getSample (0, i), 2);
                power += std::pow (wav.getSample (0, i), 2);
            }
            closest = std::min (closest, error / power);
        }
        CHECK (closest < 0.01);
    }
}
