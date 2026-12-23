#pragma once

#include "engine/Transport.h"
#include "ui/controls/Meter.h"
#include "ui/support/FrameClock.h"
#include <unordered_map>

namespace daw::ui
{
/** The levels that every meter in the window shows. Reading a level clears it, so it is read
    here once per frame and views look at the result. Add it to the clock before any view. */
class Levels final : public FrameClock::Client
{
public:
    explicit Levels (Transport& t) : transport (t) {}

    struct Channel { Ballistics left, right; };

    const Channel& track (int number) const
    {
        static const Channel silent;
        const auto c = channels.find (number);
        return c != channels.end() ? c->second : silent;
    }

    const Channel& master() const       { return masterChannel; }

    void frame (double seconds) override
    {
        for (auto& [number, level] : transport.takeTrackLevels()) update (channels[number], level, seconds);
        update (masterChannel, transport.takeMasterLevel(), seconds);
    }

private:
    Transport& transport;
    std::unordered_map<int, Channel> channels;
    Channel masterChannel;

    static void update (Channel& c, Transport::Level level, double seconds)
    {
        c.left.update (level.left, seconds);
        c.right.update (level.right, seconds);
    }
};
}
