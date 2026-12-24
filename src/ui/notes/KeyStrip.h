#pragma once

#include "ui/notes/HeldNote.h"
#include "ui/notes/NotesState.h"
#include "ui/support/Hint.h"
#include "ui/support/Workspace.h"
#include "ui/support/timeline/Timeline.h"
#include <bitset>

namespace daw::ui
{
/** The keyboard beside the note grid. Pressing a key plays it; keys light while they sound. */
class KeyStrip final : public juce::Component, public HintSource, public FrameClock::Client
{
public:
    KeyStrip (Workspace&, NotesState&, Timeline&);
    ~KeyStrip() override;

    /** Looks up the drums on the keys if the track plays a kit. */
    void readNames();

    void paint (juce::Graphics&) override;
    void frame (double) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override      { timeline.wheel (e, w); }
    void mouseMagnify (const juce::MouseEvent& e, float factor) override                            { timeline.magnify (e, factor); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    Workspace& workspace;
    NotesState& state;
    Timeline& timeline;
    int pressed = -1;
    std::bitset<128> lit;                       // what sounds, and the note that a press in the grid would add
    HeldNote sound;
    std::string named;                          // the kit whose drums these are
    std::map<int, std::string> names;

    void press (int pitch, int velocity);
};
}
