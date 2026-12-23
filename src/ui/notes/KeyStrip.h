#pragma once

#include "ui/notes/NotesState.h"
#include "ui/support/Hint.h"
#include "ui/support/Workspace.h"
#include <bitset>

namespace daw::ui
{
/** The keyboard beside the note grid. Pressing a key plays it; keys light while they sound. */
class KeyStrip final : public juce::Component, public HintSource, public FrameClock::Client
{
public:
    KeyStrip (Workspace&, NotesState&);
    ~KeyStrip() override;

    void paint (juce::Graphics&) override;
    void frame (double) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    Workspace& workspace;
    NotesState& state;
    int pressed = -1;
    std::bitset<128> sounding;

    void press (int pitch, int velocity);
};
}
