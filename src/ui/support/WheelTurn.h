#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

namespace daw::ui
{
/** A turn of the wheel or a move on a touchpad, read in the same way by everything that takes one. */
struct WheelTurn
{
    explicit WheelTurn (const juce::MouseWheelDetails& w)
        : right (w.deltaX), down (w.deltaY), isSmooth (w.isSmooth), up ((w.isReversed ? -1.0 : 1.0) * (std::abs (w.deltaY) >= std::abs (w.deltaX) ? w.deltaY : w.deltaX)) {}

    /** Where content goes. The system has already turned these around for those who scroll the natural way. */
    double right, down;
    bool isSmooth;              // a touchpad, which counts points instead of notches

    /** For something that goes one way only: the longer of the two. */
    double along() const        { return std::abs (down) >= std::abs (right) ? down : right; }

    /** What grows when the hand moves up, whichever way content scrolls: values, zoom, the height of rows. */
    double up;

    static constexpr double points = 512.0;     // of a touchpad in a 1.0, as JUCE counts them
};

/** Counts turns in whole steps, for what has nothing in between: one for a notch, or for this many points of a touchpad. */
class WheelSteps
{
public:
    /** What a turn that isn't smooth says. Windows measures how far the wheel went, and sends parts of a notch for fine
        wheels and touchpads. Elsewhere each is a notch, and its size only tells how fast it was. */
    enum class Notches { whole, measured };

   #if JUCE_WINDOWS
    static constexpr auto ofSystem = Notches::measured;
   #else
    static constexpr auto ofSystem = Notches::whole;
   #endif

    static constexpr double notch = 120.0 * 0.5 / 256.0;        // as JUCE passes on the 120 units that Windows has for one

    explicit WheelSteps (double pointsForStep = 12.0, Notches n = ofSystem) : each (pointsForStep), notches (n) {}

    /** Up is positive. What a touchpad sends after the fingers have left it doesn't count. */
    int next (const juce::MouseWheelDetails& details)
    {
        const WheelTurn turn (details);
        if (details.isInertial || turn.up == 0.0) return 0;
        if (! turn.isSmooth && notches == Notches::whole) return turn.up > 0.0 ? 1 : -1;

        rest += turn.isSmooth ? turn.up * WheelTurn::points / each : turn.up / notch;
        const int whole = (int) rest;
        rest -= whole;
        return whole;
    }

private:
    double each, rest = 0.0;
    Notches notches;
};
}
