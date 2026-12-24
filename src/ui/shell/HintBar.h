#pragma once

#include "ui/support/FrameClock.h"
#include "ui/support/Hint.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
/** Says what the pointer can do to the thing under it, and how the audio device is doing.

    It watches the mouse over the whole window and asks the component below for its hint, so
    views only have to answer. */
class HintBar final : public juce::Component
{
public:
    explicit HintBar (juce::Component& window);
    ~HintBar() override;

    struct Status { double sampleRate = 0, latencyMs = 0, load = 0; int blockSize = 0; };
    void setStatus (const Status&);
    std::function<void()> onStatusClicked;

    /** What goes on in the background and how far it is, in place of the status. Empty when nothing does. A click cancels it. */
    void setWork (const juce::String& what, float progress);
    std::function<void()> onCancelWork;

    /** Shows a message, such as why something couldn't be done. After long enough to read it,
        it goes when the pointer moves to something else, and later when it moves at all. A click on it
        can do something. */
    void say (juce::String message, bool isProblem = true, std::function<void()> onClick = {});
    const juce::String& said() const        { return message; }

    /** What is going on by itself, beside everything else. Empty once it is over. */
    void setProgress (const juce::String& now)          { if (std::exchange (progress, now) != now) repaint(); }
    const juce::String& shownProgress() const           { return progress; }

    /** What can be done with the thing under the pointer. */
    void show (Hint);
    const Hint& shown() const              { return hint; }

    std::function<juce::uint32()> clock = [] { return juce::Time::getMillisecondCounter(); };

    /** While a drag goes on, the component that began it speaks, wherever the pointer is. It knows where the
        drag has come to only after the frame that follows the pointer, so it is asked again with each. */
    void follow (const juce::MouseEvent&);
    void frame();

    /** The button is up, and what is under the pointer speaks again. */
    void release (const juce::MouseEvent&);

    /** Asks at the pointer, after a modifier key changed. */
    void refresh();

    /** Asks at the same place again, after what is there may have changed. */
    void lookAgain();

    /** Asks what is at a position in the window, or says nothing if that is outside. */
    void lookAt (juce::Point<int>, juce::ModifierKeys);

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    /** Hears the mouse in every component of the window. */
    struct Watcher final : juce::MouseListener
    {
        explicit Watcher (HintBar& b) : bar (b) {}

        void mouseMove (const juce::MouseEvent&) override       { bar.refresh(); }
        void mouseEnter (const juce::MouseEvent&) override      { bar.refresh(); }
        void mouseDrag (const juce::MouseEvent& e) override     { bar.follow (e); }
        void mouseUp (const juce::MouseEvent& e) override       { bar.release (e); }
        void mouseExit (const juce::MouseEvent& e) override     { bar.lookAt (e.getEventRelativeTo (&bar.window).getPosition(), e.mods); }

        HintBar& bar;
    };

    juce::Component& window;
    Watcher watcher { *this };
    Hint hint;
    std::optional<std::pair<juce::Point<int>, juce::ModifierKeys>> looked;      // none while a drag speaks
    juce::String message, progress, status, load, work;
    int percent = 0;
    std::function<void()> onMessageClicked;

    struct Drag { juce::Component::SafePointer<juce::Component> source; juce::Point<int> at; juce::ModifierKeys mods; };
    std::optional<Drag> drag;

    juce::uint32 messageTime = 0;
    bool isProblem = false, isLoadHigh = false;

    juce::Rectangle<int> statusArea() const         { return getLocalBounds().removeFromRight (250); }
};
}
