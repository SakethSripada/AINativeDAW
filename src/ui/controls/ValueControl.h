#pragma once

#include "ui/controls/Button.h"

namespace daw::ui
{
/** What a control edits: its range and how it is written. */
struct ValueSpec
{
    juce::String name;
    juce::NormalisableRange<double> range { 0.0, 1.0 };
    double initial = 0.0;                                               // Alt+click returns to it
    std::function<juce::String (double)> print = [] (double v)          { return juce::String (v, 2); };
    std::function<std::optional<double> (const juce::String&)> read;    // for typing; plain numbers when empty
    double travel = 200.0;                                              // pixels of drag for the whole range
    std::optional<double> detent;                                       // a value that a drag rests at for a few pixels
    bool resetsOnDoubleClick = false;                                   // where the value is typed somewhere else, as on its number

    static ValueSpec level (juce::String name);                         // a fader in decibels
    static ValueSpec pan (juce::String name);
};

/** Turns pointer movement into a value. Holding Shift is ten times finer and can change
    during the drag without a jump. */
struct FineDrag
{
    void begin (double startFraction)       { fraction = startFraction; last = 0.0; }

    double move (double distance, bool isFine)
    {
        fraction += (distance - last) * (isFine ? 0.1 : 1.0);
        last = distance;
        return juce::jlimit (0.0, 1.0, fraction);
    }

private:
    double fraction = 0.0, last = 0.0;
};

/** What moves a value besides the hand, as fractions of the range: from where to where a modulator can
    take it, and where it is now. The control itself stays where it was set. */
struct Movement
{
    double from = 0.0, to = 0.0, now = 0.0;
    bool operator== (const Movement&) const = default;
};

/** The behavior that knobs, faders and number fields share: relative drag, wheel, typing,
    reset and arrow keys. Subclasses only draw.

    Every edit is reported as begin, some changes, then end, so the owner can make it one
    undo step. */
class ValueControl : public juce::Component, public HintSource, public juce::SettableTooltipClient
{
public:
    explicit ValueControl (ValueSpec);
    ~ValueControl() override;

    std::function<void()> onBegin;
    std::function<void (double)> onChange;
    std::function<void (bool shouldKeep)> onEnd;
    std::function<void()> onMenu;           // right click

    double getValue() const                 { return value; }
    void setValue (double);                 // for showing the project's value; reports nothing
    const ValueSpec& spec() const           { return details; }
    void rename (const juce::String&);      // what it is called in hints and for screen readers
    void setMovement (std::optional<Movement> m)        { if (std::exchange (movement, m) != m) repaint(); }
    const std::optional<Movement>& getMovement() const  { return movement; }
    /** A small mark for a value that follows automation in the song. */
    void setAutomated (bool b)              { if (std::exchange (automated, b) != b) repaint(); }
    bool isAutomated() const                { return automated; }
    juce::String text() const               { return details.print (value); }
    void showEditor();

    /** A turn of the wheel stays open for a moment. Anything else that changes the project ends
        it first with this. */
    static void finishWheelEdit()           { if (wheelOwner != nullptr) wheelOwner->finishWheel(); }

    /** Takes back the drag that is going on, for Escape. False if there is none. */
    static bool cancelDrag();

    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override         { repaint(); }
    void focusLost (FocusChangeType) override           { repaint(); }
    void enablementChanged() override                   { repaint(); }

protected:
    double fraction() const                 { return details.range.convertTo0to1 (value); }
    double initialFraction() const          { return details.range.convertTo0to1 (details.initial); }
    bool isDragging() const                 { return dragging; }
    void setTravel (int pixels)             { details.travel = pixels; }
    virtual bool dragsHorizontally() const  { return false; }
    virtual juce::Rectangle<int> editorBounds() const   { return getLocalBounds(); }
    virtual TextStyle editorStyle() const               { return TextStyle::body; }

    static void drawAutomationMark (juce::Graphics&, juce::Point<float> center);

private:
    ValueSpec details;
    double value, valueBeforeDrag = 0.0;
    bool dragging = false, automated = false;
    std::optional<Movement> movement;
    class WheelEdit;
    std::unique_ptr<WheelEdit> wheelEdit;           // while a turn of the wheel is open
    static inline ValueControl* wheelOwner = nullptr;
    static inline ValueControl* dragOwner = nullptr;
    juce::uint32 enteredAt = 0;
    FineDrag drag;
    std::unique_ptr<juce::TextEditor> editor;
    juce::String offered;                           // what the editor began with
    juce::Component::SafePointer<juce::Component> focusedBefore;

    void change (double);
    void changeOnce (double);
    void step (double fractionBy);
    void finishDrag (bool shouldKeep);
    void finishWheel();
    void closeEditor (bool shouldKeep);
};
}
