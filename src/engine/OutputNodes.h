#pragma once

#include "model/PluginOutput.h"
#include <tracktion_graph/tracktion_graph.h>

namespace daw::outputs
{
/** True if a track plays one of this plugin's outputs behind the main one. */
bool areUsed (te::Plugin&);

/** Hands all channels of a plugin to the tracks that play one of its outputs. */
std::unique_ptr<te::graph::Node> send (te::Plugin&, std::unique_ptr<te::graph::Node>);

/** Brings the sound of the output to its track. Leaves any other plugin's input as it is. */
std::unique_ptr<te::graph::Node> receive (te::Plugin&, std::unique_ptr<te::graph::Node> input);
}
