#include "dsp/devices/fm/FmGraph.h"

namespace daw::dsp::fm
{
Graph Graph::of (const Inputs& inputs, std::uint8_t heard)
{
    const auto bit = [] (int i) { return (std::uint8_t) (1u << i); };

    // Everything that leads to an operator, over any number of others.
    auto reaching = inputs;
    for (int by = 0; by < numOperators; ++by)
        for (auto& r : reaching)
            if ((r & bit (by)) != 0) r = (std::uint8_t) (r | reaching[(std::size_t) by]);

    Graph graph;
    graph.needed = heard;
    for (int i = 0; i < numOperators; ++i)
        if ((heard & bit (i)) != 0) graph.needed = (std::uint8_t) (graph.needed | reaching[(std::size_t) i]);

    std::uint8_t done = (std::uint8_t) ~graph.needed;

    while (done != 0xff)
        for (int i = numOperators; --i >= 0;)
        {
            const auto needs = reaching[(std::size_t) i];
            if ((done & bit (i)) != 0) continue;

            // Two operators are in one circle if each leads to the other.
            Step step;
            std::uint8_t members = 0;
            for (int other = numOperators; --other >= 0;)
                if (other == i || ((needs & bit (other)) != 0 && (reaching[(std::size_t) other] & bit (i)) != 0))
                {
                    step.members[step.numMembers++] = (std::uint8_t) other;
                    members = (std::uint8_t) (members | bit (other));
                }

            if ((needs & ~(done | members)) != 0) continue;
            step.isLoop = (needs & bit (i)) != 0;
            graph.steps[(std::size_t) graph.numSteps++] = step;
            done = (std::uint8_t) (done | members);
        }

    return graph;
}
}
