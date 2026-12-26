#pragma once

#include "ui/support/FrameClock.h"
#include <tracktion_engine/tracktion_engine.h>

namespace daw::ui
{
namespace te = tracktion;

/** The window of a plugin or device: without a title bar of the system, dragged by whatever in it doesn't take the
    mouse, closed with Escape, and above our main window but not above other programs. Tracktion owns it and deletes
    it before the plugin, whatever the reason that the plugin goes. */
class FloatingWindow : public juce::TopLevelWindow, private FrameClock::Client
{
public:
    ~FloatingWindow() override;

    /** While one of these is there, the windows that were open are out of the way of what opens in the main window,
        which they lie above. */
    class Aside
    {
    public:
        Aside();
        ~Aside();
    private:
        std::vector<SafePointer<FloatingWindow>> windows;           // the topmost last
        JUCE_DECLARE_NON_COPYABLE (Aside)
    };

    virtual void close();                               // a moment later, since a button in the window may ask for it

    void moved() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    /** Where a new window goes: the middle of the main one, or as near to it as leaves what was clicked in sight. */
    static juce::Point<int> placeFor (juce::Point<int> size, juce::Rectangle<int> main, juce::Rectangle<int> screen, juce::Point<int> clicked);

protected:
    explicit FloatingWindow (te::Plugin&);

    te::Plugin& plugin;

    /** Shows it where it was the last time, or where a new one fits. Call when it has its size. */
    void open();
    /** The screen it was on the last time, or that of the main window. */
    static const juce::Displays::Display* screenFor (const te::Plugin&);
    /** Moves it so that all of it can be seen, if the screen is large enough. */
    void keepOnScreen();
    virtual void refresh()                              {}      // once per frame

private:
    juce::ComponentDragger dragger;
    FrameClock::Window window { *this };
    bool isPlaced = false;
    double lastLook = 0.0;

    void frame (double seconds) final;
    bool isOverAnother() const;
};
}
