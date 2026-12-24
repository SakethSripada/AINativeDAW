#pragma once

#include "commands/Values.h"
#include "engine/Transport.h"
#include <optional>

namespace daw::mcp
{
/** What agents may do with the transport. Message thread only. */
class Playback
{
public:
    virtual ~Playback() = default;

    /** Starts at a position, or where the playhead is. With a loop, repeats those bars and starts
        at the first of them unless told otherwise. */
    virtual Status play (std::optional<notation::Position> from, std::optional<commands::BarRange> loop) = 0;
    virtual void stop() = 0;

    /** What the user's own loop goes around, unlike the bars given to play. */
    virtual void setLooping (bool) = 0;
    virtual void loopSong() = 0;
    virtual void loopBars (commands::BarRange) = 0;
    virtual void loopClip (int number) = 0;
};

/** Plays the project through the transport that the user has too. */
class TransportPlayback final : public Playback
{
public:
    TransportPlayback (const Project& p, Transport& t) : project (p), transport (t) {}

    Status play (std::optional<notation::Position> from, std::optional<commands::BarRange> loop) override;
    void stop() override                                { transport.stop(); }

    void setLooping (bool on) override                  { transport.setLooping (on); }
    void loopSong() override                            { transport.setLoopMode (LoopMode::song); }
    void loopBars (commands::BarRange) override;
    void loopClip (int number) override                 { transport.setLoopedClip (number); }

private:
    const Project& project;
    Transport& transport;

    Transport::Range rangeOf (commands::BarRange) const;
};
}
