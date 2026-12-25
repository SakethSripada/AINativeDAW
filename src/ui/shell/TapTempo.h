#pragma once

#include "ui/controls/Button.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Finds the tempo from clicks in time with the music. It shows what it hears after each, and sets the tempo of
    the song once the clicks have stopped, so that this is one step to undo. */
class TapTempo final : public Button, private juce::Timer
{
public:
    explicit TapTempo (Workspace&);

    /** Time in milliseconds. */
    void tap (double now);

    /** What the taps since the last pause say, or 0 while there are too few. */
    double heard() const;

    void finish();

private:
    Workspace& workspace;
    std::vector<double> taps;

    static constexpr double longestGap = 2000.0;        // 30 bpm; whoever waits longer begins anew
    static constexpr double fastest = 300.0;
    static constexpr std::size_t enough = 3, most = 16;

    void mouseDown (const juce::MouseEvent&) override;
    void timerCallback() override       { finish(); }
};
}
