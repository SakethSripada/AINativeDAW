#pragma once

#include "engine/Transport.h"

namespace daw::ui
{
/** A note that sounds while something is pressed, and long enough to be heard after a quick click. */
class HeldNote
{
public:
    explicit HeldNote (Transport& t) : transport (t) {}
    ~HeldNote()                         { stop(); }

    static constexpr double shortest = 0.15;            // seconds

    void press (int track, int pitch, int velocity)
    {
        transport.audition (track, pitch, velocity, Transport::Audition::held);
        sounds = true;
        isHeld = true;
        startedAt = now;
    }

    void release()                      { isHeld = false; if (sounds && now - startedAt >= shortest) stop(); }
    bool isSounding() const             { return sounds; }

    void frame (double seconds)
    {
        now = seconds;
        if (sounds && ! isHeld && now - startedAt >= shortest) stop();
    }

private:
    Transport& transport;
    bool sounds = false, isHeld = false;
    double now = 0.0, startedAt = 0.0;

    void stop()                         { if (std::exchange (sounds, false)) transport.endAudition(); }
};
}
