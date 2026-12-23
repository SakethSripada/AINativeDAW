#pragma once

#include "model/Project.h"

namespace daw
{
/** Creates a Tracktion engine configured for this application.

    The settings live here so the app, the headless server and the tests all run
    the same engine. */
std::unique_ptr<te::Engine> createEngine (const juce::String& applicationName);

/** Where recordings go: beside the project's file, or in the user's music folder until it has one.
    Set the edit's editFileRetriever when the project gets a file. */
juce::File recordingFolder (const te::Edit&);

/** Creates an empty project with this application's defaults. */
std::unique_ptr<Project> createProject (te::Engine&);

/** Opens saved state. Returns nullptr if Tracktion can't make an edit from it. */
std::unique_ptr<Project> openProject (te::Engine&, juce::ValueTree);
}
