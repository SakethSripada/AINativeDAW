#include "Playback.h"

namespace daw::mcp
{
namespace
{
te::TimePosition timeOf (const Project& project, const notation::Position& p)
{
    return project.edit().tempoSequence.toTime (te::BeatPosition::fromBeats (notation::toBeats (project.toTicks (p))));
}
}

Status TransportPlayback::play (std::optional<notation::Position> from, std::optional<commands::BarRange> loop)
{
    if (project.edit().engine.getDeviceManager().getDefaultWaveOutDevice() == nullptr)
        return Error { "there is no audio output to play through" };

    auto& transport = project.edit().getTransport();
    if (transport.isPlaying()) transport.stop (false, false);

    if (loop)
    {
        transport.setLoopRange ({ timeOf (project, { loop->first }), timeOf (project, { loop->end }) });
        if (! from) from = notation::Position { loop->first };
    }

    transport.looping = loop.has_value();
    if (from) transport.setPosition (timeOf (project, *from));
    transport.play (false);
    return Ok {};
}

void TransportPlayback::stop()
{
    project.edit().getTransport().stop (false, false);
}
}
