#pragma once

#include "modulation/Modulator.h"
#include <tracktion_graph/tracktion_graph.h>

namespace daw::modulation
{
/** Puts a tap in front of a device for each follower that moves it. A render hears
    nothing of what played before it. Message thread, while the graph is built. */
std::unique_ptr<te::graph::Node> tapInput (te::Plugin&, std::unique_ptr<te::graph::Node> input, te::graph::PlayHeadState&,
                                           bool isForRendering, const te::EngineBehaviour::SoundOfTrack& soundOf);
}
