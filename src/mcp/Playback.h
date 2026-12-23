#pragma once

#include "commands/Values.h"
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
};

/** Plays the project through the engine's transport. */
class TransportPlayback final : public Playback
{
public:
    explicit TransportPlayback (const Project& p) : project (p) {}

    Status play (std::optional<notation::Position> from, std::optional<commands::BarRange> loop) override;
    void stop() override;

private:
    const Project& project;
};
}
