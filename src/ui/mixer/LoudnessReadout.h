#pragma once

#include "ui/support/Hint.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** How loud the output is: the last three seconds large, and what was measured since play
    began below it. */
class LoudnessReadout final : public juce::Component, public HintSource
{
public:
    explicit LoudnessReadout (Workspace&);

    void showLoudness();                    // once per frame

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    Workspace& workspace;
    struct Texts { juce::String shortTerm, integrated, truePeak, range; bool isTooLoud = false; bool operator== (const Texts&) const = default; } shown;
};
}
