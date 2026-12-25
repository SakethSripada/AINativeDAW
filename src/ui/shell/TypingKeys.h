#pragma once

#include "ui/support/Recording.h"

namespace daw::ui
{
/** Plays the current track from the letters of the computer's keyboard, laid out like piano keys:
    Z is C4 and Q is C5, with the black keys on the row above each. While this is on, letters, digits
    and signs are not shortcuts, also those between the keys. */
class TypingKeys final : public juce::KeyListener
{
public:
    explicit TypingKeys (Recording& r) : recording (r) {}
    ~TypingKeys() override                          { setOn (false); }

    bool isOn() const                               { return on; }
    void setOn (bool);
    int lowestPitch() const                         { return lowest; }

    /** Ends the notes of keys that are no longer held. The system doesn't report a key that is
        let go in another window, so this is also called for every frame. */
    void releaseUnheld();

    bool keyPressed (const juce::KeyPress&, juce::Component*) override;
    bool keyStateChanged (bool, juce::Component*) override      { releaseUnheld(); return false; }

private:
    Recording& recording;
    bool on = false;
    int lowest = 60;
    std::map<int, int> held;                        // key code, pitch
};
}
