#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace daw::ui
{
/** Calls everything in one window that moves on its own, once per screen refresh.

    Clients compare with what they last drew and repaint only what differs, so a stopped
    transport costs nothing. There is one of these per window, and no view has a timer. */
class FrameClock
{
public:
    struct Client
    {
        virtual ~Client() = default;
        virtual void frame (double seconds) = 0;
    };

    explicit FrameClock (juce::Component& window) : vblank (&window, [this] (double seconds) { tick (seconds); }) {}

    void add (Client& c)            { clients.add (&c); }
    void remove (Client& c)         { clients.remove (&c); }

    /** Public so that tests and benchmarks can run frames without a screen. */
    void tick (double seconds)      { clients.call ([=] (Client& c) { c.frame (seconds); }); }

private:
    juce::ListenerList<Client> clients;
    juce::VBlankAttachment vblank;
};
}
