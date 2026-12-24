#pragma once

#include "ui/support/Hint.h"
#include "ui/mixer/LoudnessTarget.h"

namespace daw::ui
{
/** How loud the output is: the last three seconds large, and what was measured since play
    began below it. */
class LoudnessReadout final : public juce::Component, public HintSource
{
public:
    explicit LoudnessReadout (Workspace&);

    static constexpr int height = 22 + 3 * 13;

    void setTarget (const LoudnessTarget&);
    void showLoudness();                    // once per frame

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    Workspace& workspace;
    LoudnessTarget target = loudnessTargets().front();
    struct Texts { juce::String shortTerm, integrated, truePeak, range; enum class Fit { unknown, low, right, high } fit = Fit::unknown; bool isPeakTooHigh = false; bool operator== (const Texts&) const = default; } shown;
};
}
