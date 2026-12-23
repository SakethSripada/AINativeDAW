#include "app/Document.h"
#include "engine/EngineHost.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;

TEST_CASE ("recordings go beside the project's own file, never beside a recovered copy", "[document]")
{
    const auto engine = createEngine ("AINativeDAW-tests");
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("daw-document-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt()));
    const auto recordings = [] (app::Document& d) { return recordingFolder (d.session().project().edit()); };

    app::Document unsaved (*engine);
    CHECK_FALSE (recordings (unsaved).isAChildOf (folder));

    app::Document recovered (createProject (*engine), { folder.getChildFile ("Beat.song"), "Beat", true });
    CHECK (recordings (recovered).isAChildOf (folder));

    // Saving to another folder moves later recordings there.
    FileWorker files;
    bool isDone = false;
    const auto moved = folder.getChildFile ("Elsewhere").getChildFile ("Beat 2.song");
    recovered.save (moved, files, [&] (const Result<juce::String>& result) { CHECK (result); isDone = true; juce::MessageManager::getInstance()->stopDispatchLoop(); });
    juce::MessageManager::getInstance()->runDispatchLoop();
    CHECK (isDone);
    CHECK (recordings (recovered).isAChildOf (moved.getParentDirectory()));
    folder.deleteRecursively();
}
