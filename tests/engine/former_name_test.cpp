#include "engine/FormerName.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;

TEST_CASE ("what was kept under the former name is found under the new one", "[engine]")
{
    const juce::TemporaryFile place;
    const auto root = place.getFile(), before = root.getChildFile ("Old"), now = root.getChildFile ("New");
    REQUIRE (before.getChildFile ("Presets").createDirectory());
    REQUIRE (before.getChildFile ("Old.settings").replaceWithText ("settings"));
    REQUIRE (before.getChildFile ("Presets/Mine.preset").replaceWithText ("preset"));

    takeOver (before, now);
    CHECK_FALSE (before.exists());
    CHECK (now.getChildFile ("New.settings").loadFileAsString() == "settings");
    CHECK (now.getChildFile ("Presets/Mine.preset").loadFileAsString() == "preset");

    // Later the new one stays as it is.
    REQUIRE (before.getChildFile ("Old.settings").create());
    takeOver (before, now);
    CHECK (before.exists());
    CHECK (now.getChildFile ("New.settings").loadFileAsString() == "settings");
    root.deleteRecursively();
}
