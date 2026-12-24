#include "commands/SessionFixture.h"
#include "engine/ProjectFile.h"
#include <catch2/catch_approx.hpp>
#include <regex>

/** Projects from before. Each file in data was saved by the program as it was then, from the script beside it,
    with what it answered to questions about it. */
using namespace daw;
using Catch::Approx;

namespace
{
const juce::File dataFolder { DAW_PROJECTS_DATA };

struct OlderProjects : test::SessionFixture
{
    juce::File work = juce::File::createTempFile ("older");

    OlderProjects()
    {
        work.createDirectory();
        std::vector<float> tone (2 * 44100);
        for (std::size_t i = 0; i < tone.size(); ++i) tone[i] = 0.2f * std::sin ((float) i * 0.047f);
        test::writeAudio (work.getChildFile ("Tone.wav"), tone);
    }

    ~OlderProjects()                                    { work.deleteRecursively(); }

    juce::String text (const juce::String& name) const  { return dataFolder.getChildFile (name).loadFileAsString().replace ("@FOLDER@", work.getFullPathName()); }

    std::unique_ptr<Project> open (const juce::File& file)
    {
        auto project = projectfile::open (*engine, file);
        if (! project) FAIL (project.error().message);
        return std::move (*project);
    }

    /** The old answers, with the path of the file as this system writes it and in the quotes of an answer. */
    juce::String answers() const
    {
        const auto path = work.getChildFile ("Tone.wav").getFullPathName().replace ("\\", "\\\\");
        return dataFolder.getChildFile ("song.answers").loadFileAsString().replace ("@FOLDER@/Tone.wav", path);
    }

    /** The answers of a project to the questions, which begin with ## in the file of the old ones. */
    static void compare (commands::Session& opened, const juce::String& answers)
    {
        for (auto& part : juce::StringArray::fromTokens (answers.replace ("## ", "\x01"), "\x01", ""))
        {
            if (part.trim().isEmpty()) continue;
            const auto question = part.upToFirstOccurrenceOf ("\n", false, false).trim();
            const auto answer = commands::read (opened, question.toStdString());
            INFO (question);
            if (! answer) { FAIL_CHECK (answer.error().message); continue; }
            CHECK (withoutNewWords (toString (*answer)) == withoutNewWords (part.fromFirstOccurrenceOf ("\n", false, false).trim()));
        }
    }

    /** Answers tell more now, and devices have more settings. */
    static juce::String withoutNewWords (const juce::String& answer)
    {
        return juce::String (std::regex_replace (answer.toStdString(), std::regex (" loop=song| \\([0-9]+ more at default\\)| kind=[a-z]+| sound=(\"[^\"]*\"|[^ \n]+)"), ""));
    }

    static juce::String toString (const std::string& answer)    { return juce::String (juce::CharPointer_UTF8 (answer.c_str())).fromFirstOccurrenceOf ("\n", false, false).trim(); }
};
}

TEST_CASE_METHOD (OlderProjects, "a project of an older version opens with everything in place, and can be worked on", "[projects]")
{
    const auto file = work.getChildFile ("Older.song"), again = work.getChildFile ("Again.song");
    REQUIRE (file.replaceWithText (text ("song.song")));
    commands::Session opened (open (file));
    compare (opened, answers());

    // Clips that lay over others before go on playing with them.
    const auto script = [&] (const std::string& line) { const auto done = opened.run (line, {}); INFO (line); if (! done) FAIL (done.error().message); };
    script ("clip.move(c4, to=13); c3.mute = on; clip.copy(c1, to=20, over=cut); track.ungroup(t3)");
    REQUIRE (opened.undo());
    compare (opened, answers());

    REQUIRE (projectfile::save (opened.project(), again));
    commands::Session reopened (open (again));
    compare (reopened, answers());
}

TEST_CASE_METHOD (OlderProjects, "a project of an older version sounds as if it had just been made", "[projects]")
{
    const auto file = work.getChildFile ("Older.song");
    REQUIRE (file.replaceWithText (text ("song.song")));
    const auto older = renderAudio (*open (file));
    run (text ("song.txt").toStdString());
    const auto now = renderAudio (session.project());
    REQUIRE (older.getNumSamples() == now.getNumSamples());

    constexpr int step = 4410;
    for (int at = 0; at + step <= now.getNumSamples(); at += step)
    {
        INFO ("at " << at / 44100.0 << " s");
        CHECK (older.getRMSLevel (0, at, step) == Approx (now.getRMSLevel (0, at, step)).margin (0.003));
    }
}
