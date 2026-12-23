#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace daw
{
namespace te = tracktion;

/** Creates a Tracktion engine configured for this application.

    The settings live here so the app, the headless server and the tests all run
    the same engine. */
std::unique_ptr<te::Engine> createEngine (const juce::String& applicationName);

/** Creates an empty edit with this application's defaults. Returns nullptr on failure. */
std::unique_ptr<te::Edit> createEmptyEdit (te::Engine&);
}
