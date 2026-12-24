#include "Playback.h"

namespace daw::mcp
{
Transport::Range TransportPlayback::rangeOf (commands::BarRange bars) const
{
    return { project.toTicks ({ bars.first }), project.toTicks ({ bars.end }) };
}

Status TransportPlayback::play (std::optional<notation::Position> from, std::optional<commands::BarRange> loop)
{
    if (project.edit().engine.getDeviceManager().getDefaultWaveOutDevice() == nullptr)
        return Error { "there is no audio output to play through" };

    if (project.edit().getTransport().isRecording()) return Error { "a recording is running, which playing would end" };
    if (transport.isPlaying()) transport.stop();
    transport.refreshLoop();
    if (loop && ! from) from = notation::Position { loop->first };
    if (from) transport.setPosition (project.toTicks (*from));

    if (loop) transport.borrowLoop (rangeOf (*loop));
    else if (const auto usual = transport.loopRange(); from && (transport.position() < usual.start || transport.position() >= usual.end)) transport.borrowLoop ({});

    transport.play();
    return Ok {};
}

void TransportPlayback::loopBars (commands::BarRange bars)
{
    transport.setLoopRange (rangeOf (bars));
    transport.setLooping (true);
}
}
