#include "EngineFixture.h"

using namespace daw;

TEST_CASE_METHOD (test::EngineFixture, "what the engine wants to tell goes into the log and not onto the screen", "[engine]")
{
    struct Kept final : juce::Logger
    {
        juce::StringArray lines;
        void logMessage (const juce::String& m) override    { lines.add (m); }
    } log;

    juce::Logger::setCurrentLogger (&log);
    auto& ui = engine->getUIBehaviour();
    ui.showInfoMessage ("Converted to submix track");
    ui.showWarningMessage ("Can't do that");
    ui.showWarningAlert ("Problem", "Something");
    juce::Logger::setCurrentLogger (nullptr);

    CHECK (log.lines == juce::StringArray { "Engine: Converted to submix track", "Engine: Can't do that", "Engine: Problem: Something" });
    CHECK (juce::Desktop::getInstance().getNumComponents() == 0);
}
