#pragma once

#include "ui/controls/ValueControl.h"

namespace daw::ui
{
/** A small horizontal fader: a rail with a cap. Also drawn directly by the track list. */
void drawRailFader (juce::Graphics&, juce::Rectangle<int> area, double fraction, bool isHovered, bool isEnabled = true);

/** A channel fader. Pointer and cap move together; clicking the rail does nothing. */
class Fader final : public ValueControl
{
public:
    enum class Direction { horizontal, vertical };

    Fader (ValueSpec, Direction);

    static constexpr int capHeight = 26, capWidth = 20, railCap = 6;

    void resized() override;
    void paint (juce::Graphics&) override;
    bool dragsHorizontally() const override     { return direction == Direction::horizontal; }

private:
    Direction direction;
};
}
