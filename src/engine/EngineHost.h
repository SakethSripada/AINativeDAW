#pragma once

#include "model/Project.h"

namespace daw
{
/** Creates a Tracktion engine configured for this application.

    The settings live here so the app, the headless server and the tests all run
    the same engine. */
std::unique_ptr<te::Engine> createEngine (const juce::String& applicationName);

/** Makes the window that shows a plugin's own interface. Tracktion opens it when asked by
    Plugin::showWindowExplicitly, and always closes it before the plugin is deleted. Without a
    factory no windows open. */
using PluginWindowFactory = std::function<std::unique_ptr<juce::Component> (te::Plugin&)>;
void setPluginWindowFactory (te::Engine&, PluginWindowFactory);

/** Creates an empty project with this application's defaults. */
std::unique_ptr<Project> createProject (te::Engine&);

/** Opens saved state. Returns nullptr if Tracktion can't make an edit from it. */
std::unique_ptr<Project> openProject (te::Engine&, juce::ValueTree);
}
