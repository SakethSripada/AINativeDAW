#pragma once

#include "ui/controls/EmptyState.h"
#include "ui/controls/InputLevel.h"
#include "ui/support/Hint.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The microphones and line inputs, each with what comes in at the moment, so that one sees which is which. */
class InputList final : public juce::Component, public HintSource, private FrameClock::Client
{
public:
    static constexpr int rowHeight = 44;

    explicit InputList (Workspace&);
    ~InputList() override;

    std::function<void (const recording::AudioInput&)> onAdd;
    std::function<void()> onChoose;

    /** Opens the inputs, for which the system may ask the user first. */
    void open();
    void close();

    /** For pictures and tests, which have no microphone. */
    void show (std::vector<recording::AudioInput>);
    void setLevel (int row, float gain);

    const recording::AudioInput* chosen() const     { return selected >= 0 && selected < (int) inputs.size() ? &inputs[(std::size_t) selected] : nullptr; }
    void choose (int row);
    void step (int by)                              { choose (juce::jlimit (0, juce::jmax (0, (int) inputs.size() - 1), selected + by)); }

    void paint (juce::Graphics&) override;
    void resized() override                         { empty.setBounds (getLocalBounds()); }
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    Workspace& workspace;
    std::vector<recording::AudioInput> inputs;
    std::vector<InputLevel> levels;
    EmptyState empty;
    int selected = -1;
    bool isOpen = false;
    double lastFrame = 0;

    juce::Rectangle<int> rowArea (int row) const    { return { 0, row * rowHeight, getWidth(), rowHeight }; }
    juce::Rectangle<int> meterArea (int row) const  { return rowArea (row).reduced (12, 0).removeFromRight (getWidth() * 2 / 5).withSizeKeepingCentre (getWidth() * 2 / 5, 8); }
    void frame (double) override;
};
}
