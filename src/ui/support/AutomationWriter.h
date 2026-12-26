#pragma once

#include "commands/Session.h"
#include "engine/Transport.h"
#include "ui/support/Automation.h"
#include <functional>

namespace daw::ui
{
/** What a hand did with values while the song played, as automation. While a control is held, its value holds
    from the playhead on; when it is let go, the curve from before goes on. Kept by the drag of the control. */
class AutomationWriter
{
public:
    /** Where the song is, and what it goes around if it does. */
    struct Playhead
    {
        std::function<Ticks()> position;
        std::function<std::optional<Transport::Range>()> loop;
        static Playhead of (const Transport&);
    };

    AutomationWriter (const Project&, Playhead);

    /** Nothing if one of the values can't be automated. */
    static bool canWrite (const Project&, const std::vector<commands::Session::PropertyValue>&);

    /** Where a value was before the hand took it, if it has moved already. For one without a curve. */
    void cameFrom (AutomationKey, float level);

    /** The values as they are set now. */
    void write (const std::vector<commands::Session::PropertyValue>&);

    /** Draws all of it: open as long as the hand is there, and finished after that. */
    Status draw (commands::Transaction&, bool isFinished) const;

    /** The control was let go here. */
    void finish();

    /** The values that it draws. */
    std::vector<AutomationKey> keys() const;

private:
    /** A curve as it was, and what is written over it from `start` on. */
    struct Written
    {
        AutomationKey key;
        std::vector<AutomationPoint> before;        // never empty
        Ticks start = 0;
        std::vector<AutomationPoint> drawn;         // by time, the first at `start`
    };

    const Project& project;
    const Playhead playhead;
    std::vector<Written> list;
    std::vector<std::pair<AutomationKey, float>> origins;

    void goTo (Written&, Ticks now) const;
    static std::vector<AutomationPoint> curveOf (const Written&, bool isFinished);
};

/** The same curve with fewer points: none that is closer than this to the line without it. */
std::vector<AutomationPoint> simplified (const std::vector<AutomationPoint>&, float tolerance);
}
