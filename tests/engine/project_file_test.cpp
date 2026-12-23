#include "EngineFixture.h"
#include "commands/Query.h"
#include "engine/ProjectFile.h"

using namespace daw;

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
    run ("t1.vol = -5");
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
    const auto written = [] (const juce::File& f) { return f.getFullPathName().replace ("\\", "\\\\"); };
    const auto expected = juce::String (read (session)).replace (written (original), written (moved)).fromFirstOccurrenceOf ("\n", false, false);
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
