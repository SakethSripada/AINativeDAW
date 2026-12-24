#pragma once

#include "model/Project.h"

namespace daw
{
/** Makes what stretched clips sound like before a project is rendered, as rendering can't wait for it. Any
    thread that may read the project. */
void prepareStretchedClips (te::Edit&, const std::atomic<bool>& isCanceled);

/** Takes the clips whose file is gone out of a project that is only rendered. The engine would wait for the file
    at every block. */
void leaveOutMissingFiles (te::Edit&);

/** Creates a Tracktion engine configured for this application.

    The settings live here so the app, the headless server and the tests all run
    the same engine. */
std::unique_ptr<te::Engine> createEngine (const juce::String& applicationName);

/** Makes the window that shows a plugin's own interface. Tracktion opens it when asked by
    Plugin::showWindowExplicitly, and always closes it before the plugin is deleted. Without a
    factory no windows open. */
using PluginWindowFactory = std::function<std::unique_ptr<juce::Component> (te::Plugin&)>;
void setPluginWindowFactory (te::Engine&, PluginWindowFactory);

/** How many threads work out the sound, from the next time playback or an export starts. 0 uses
    every core. The result is the same with any number. */
void setAudioThreads (te::Engine&, int number);

/** Where recordings go: beside the project's file, or in the user's music folder until it has one.
    Set the edit's editFileRetriever when the project gets a file. */
juce::File recordingFolder (const te::Edit&);

/** Creates an empty project with this application's defaults. */
std::unique_ptr<Project> createProject (te::Engine&);

/** Opens saved state. Returns nullptr if Tracktion can't make an edit from it. */
std::unique_ptr<Project> openProject (te::Engine&, juce::ValueTree);
}
