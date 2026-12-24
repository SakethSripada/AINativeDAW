#pragma once

#include "ui/mixer/StripGroup.h"
#include "ui/support/Hint.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** What the rows of the strips are, at their left. The names of the returns are there once for all strips: a
    click on one lets the faders set how much each track sends to it. */
class MixerLabels final : public juce::Component, public HintSource
{
public:
    MixerLabels (Workspace& w, StripGroup& g) : workspace (w), group (g) { setTitle ("Rows"); }

    static constexpr int width = 76;
    std::function<void()> onTurnsWidth;             // the knobs are to set the other of pan and width

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override     { setHovered (rowAt (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override       { setHovered (nothing); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    static constexpr int nothing = -1, pan = -2;

    Workspace& workspace;
    StripGroup& group;
    int hovered = nothing;

    StripLayout layout() const          { return { getLocalBounds(), StripWidth::normal, group.rows() }; }
    int rowAt (juce::Point<int>) const;             // a place in the list of returns, or one of the above
    void setHovered (int now)           { if (std::exchange (hovered, now) != now) repaint(); }
};
}
