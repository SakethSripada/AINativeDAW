#include "EngineFixture.h"
#include "commands/Query.h"
#include "engine/Export.h"
#include "engine/ProjectFile.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;

namespace
{
struct Folder
{
    juce::File path = juce::File::createTempFile ("project");
    Folder()    { path.createDirectory(); }
    ~Folder()   { path.deleteRecursively(); }
};

struct Fixture : test::EngineFixture
{
    Folder folder;
    commands::Session session { newProject() };

    void run (const std::string& script)
    {
        const auto outcome = session.run (script, {});
        if (! outcome) FAIL (outcome.error().message);
    }

    static std::string read (const commands::Session& s)      { return *commands::read (s, "song;clips();devices();pat1.notes"); }

    juce::AudioBuffer<float> load (const juce::File& file)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        REQUIRE (reader != nullptr);
        juce::AudioBuffer<float> audio (2, (int) reader->lengthInSamples);
        reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
        return audio;
    }
};
}

TEST_CASE_METHOD (Fixture, "a saved project can be moved with its samples", "[project]")
{
    const auto original = folder.path.getChildFile ("one"), moved = folder.path.getChildFile ("two");
    original.getChildFile ("Samples").createDirectory();
    const auto sample = original.getChildFile ("Samples/kick.wav");
    test::writeConstant (sample, 0.5f, 1000);

    run ("song.tempo = 140; k = track.add('Kick'); k.vol = -4; s = device.add(k, 'sampler'); s.sample = '" + sample.getFullPathName().toStdString()
         + "'; clip.add(k, at=1, len=8bar, notes='1 3v60 4%50')");
    run ("k = t1; t1.vol = -5");
    REQUIRE (session.undo());
    REQUIRE (projectfile::save (session.project(), original.getChildFile ("Beat.song")));
    CHECK (session.canRedo());
    CHECK (session.redo());
    REQUIRE (session.undo());

    REQUIRE (original.moveFileTo (moved));
    auto opened = projectfile::open (*engine, moved.getChildFile ("Beat.song"));
    if (! opened) FAIL (opened.error().message);
    CHECK (projectfile::missingFiles (**opened).empty());
    const commands::Session loaded (std::move (*opened));
    const auto expected = juce::String (read (session)).replace (original.getFullPathName(), moved.getFullPathName()).fromFirstOccurrenceOf ("\n", false, false);
    CHECK (juce::String (read (loaded)).fromFirstOccurrenceOf ("\n", false, false) == expected);
}

TEST_CASE_METHOD (Fixture, "files that aren't projects are refused", "[project]")
{
    const auto file = folder.path.getChildFile ("x.song");
    CHECK (projectfile::open (*engine, file).error().message.find ("there is no file") == 0);

    for (auto text : { "", "hello", "<EDIT/>", "<OTHER><DAW_PROJECT/></OTHER>" })
    {
        file.replaceWithText (text);
        CHECK (! projectfile::open (*engine, file));
    }

    file.replaceWithText ("<EDIT><DAW_PROJECT formatVersion=\"99\"/></EDIT>");
    CHECK (projectfile::open (*engine, file).error().message.find ("newer version") != std::string::npos);
}

TEST_CASE_METHOD (Fixture, "a song exports with its master devices and tail", "[project]")
{
    const auto sample = folder.path.getChildFile ("long.wav"), output = folder.path.getChildFile ("out/song.wav");
    test::writeConstant (sample, 0.5f, 88200);
    run ("k = track.add('Kick'); s = device.add(k, 'sampler'); s.velocity = 0%; s.sample = '" + sample.getFullPathName().toStdString()
         + "'; clip.add(k, at=1, len=1, notes='1'); u = device.add(master, 'utility'); u.gain = -6.0206dB");

    ExportOptions options;
    options.file = output;
    const auto job = Export::create (session.project(), options);
    if (! job) FAIL (job.error().message);
    const auto status = (*job)->renderNow();
    if (! status) FAIL (status.error().message);

    const auto audio = load (output);
    CHECK (audio.getSample (0, 10000) == Approx (0.25f).margin (0.005));
    CHECK (audio.getSample (1, 80000) == Approx (0.25f).margin (0.005));        // past the clip's end, still ringing
    CHECK (audio.getNumSamples() > 95000);
    CHECK (audio.getNumSamples() < 5 * 48000);
    CHECK (folder.path.getChildFile ("out").getNumberOfChildFiles (juce::File::findFiles) == 1);
}

TEST_CASE_METHOD (Fixture, "exports that can't work say why", "[project]")
{
    ExportOptions options;
    options.file = folder.path.getChildFile ("song.wav");
    CHECK (Export::create (session.project(), options).error().message.find ("nothing in the song") != std::string::npos);

    const auto sample = folder.path.getChildFile ("gone.wav");
    test::writeConstant (sample, 0.5f, 100);
    run ("k = track.add('Kick'); s = device.add(k, 'sampler'); s.sample = '" + sample.getFullPathName().toStdString() + "'; clip.add(k, at=1, notes='1')");
    sample.deleteFile();
    CHECK (Export::create (session.project(), options).error().message.find ("gone.wav is missing") != std::string::npos);

    options.file = folder.path.getChildFile ("song.xyz");
    CHECK (Export::create (session.project(), options).error().message.find ("must end in") != std::string::npos);
}
