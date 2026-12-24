#pragma once

#include "engine/EngineHost.h"

namespace daw::test
{
/** An engine with settings of its own, since many programs with tests run at the same time. They go when the program ends. */
inline std::unique_ptr<te::Engine> createTestEngine()
{
    struct Settings
    {
        const juce::String name = "AINativeDAW-tests/" + juce::Uuid().toString();
        juce::File folder;
        ~Settings()     { folder.deleteRecursively(); }
    };

    static Settings settings;
    auto engine = createEngine (settings.name);
    settings.folder = engine->getPropertyStorage().getAppPrefsFolder();
    return engine;
}
}
