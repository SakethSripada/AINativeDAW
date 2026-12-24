#include "ValueControl.h"
#include "ui/controls/LevelScale.h"
#include "ui/support/FrameClock.h"
#include "ui/support/WheelTurn.h"

namespace daw::ui
{
ValueSpec ValueSpec::level (juce::String name)
{
    ValueSpec s;
    s.name = std::move (name);
    s.range = { -100.0, 6.0,
                [] (double, double, double f)       { return LevelScale::decibelsAt (f); },
                [] (double, double, double db)      { return LevelScale::fractionOf (db); } };
    s.print = [] (double db) { return decibelText (db) + " dB"; };
    return s;
}

ValueSpec ValueSpec::pan (juce::String name)
{
    ValueSpec s;
    s.name = std::move (name);
    s.range = { -100.0, 100.0, 1.0 };

    s.print = [] (double v)
    {
        const int side = juce::roundToInt (std::abs (v));
        return side == 0 ? juce::String ("Center") : juce::String (side) + (v < 0 ? " L" : " R");
    };

    s.read = [] (const juce::String& t) -> std::optional<double>
    {
        if (t.trim().startsWithIgnoreCase ("c")) return 0.0;
        if (! t.containsAnyOf ("0123456789")) return {};
        const auto v = t.retainCharacters ("0123456789.-").getDoubleValue();
        return t.containsAnyOf ("lL") ? -v : v;
    };

    return s;
}

/** Ends the edit when the wheel has rested for a moment. One turn of it is one undo step. */
class ValueControl::WheelEdit final : public FrameClock::Client
{
public:
    explicit WheelEdit (ValueControl& c) : control (c)  { clock->add (*this); }
    ~WheelEdit() override                               { clock->remove (*this); }

    void turned()                                       { lastTurn.reset(); }

private:
    ValueControl& control;
    juce::SharedResourcePointer<FrameClock> clock;
    std::optional<double> lastTurn;                     // by the clock's time, known from the next frame on

    void frame (double seconds) override
    {
        if (! lastTurn) lastTurn = seconds;
        else if (seconds - *lastTurn >= 0.4) control.finishWheel();
    }
};

ValueControl::ValueControl (ValueSpec s) : details (std::move (s)), value (details.initial)
{
    setTitle (details.name);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);
}

void ValueControl::rename (const juce::String& name)
{
    details.name = name;
    setTitle (name);
}

ValueControl::~ValueControl()
{
    if (dragOwner == this) dragOwner = nullptr;
    if (wheelOwner == this) wheelOwner = nullptr;
}

bool ValueControl::cancelDrag()
{
    if (dragOwner == nullptr) return false;
    dragOwner->finishDrag (false);
    return true;
}

void ValueControl::setValue (double v)
{
    if (dragging || wheelEdit != nullptr || v == value) return;
    value = v;
    repaint();
}

void ValueControl::change (double v)
{
    v = details.range.snapToLegalValue (v);
    if (v == value) return;
    value = v;
    repaint();
    if (onChange) onChange (v);
}

void ValueControl::changeOnce (double v)
{
    finishWheel();
    if (onBegin) onBegin();
    change (v);
    if (onEnd) onEnd (true);
}

void ValueControl::step (double by)
{
    changeOnce (details.range.convertFrom0to1 (juce::jlimit (0.0, 1.0, fraction() + by)));
}

//==============================================================================
void ValueControl::mouseEnter (const juce::MouseEvent&)
{
    enteredAt = juce::Time::getMillisecondCounter();
    repaint();
}

void ValueControl::mouseExit (const juce::MouseEvent&)
{
    finishWheel();
    repaint();
}

void ValueControl::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        finishWheel();
        if (onMenu) onMenu();
        return;
    }

    if (! isEnabled() || ! e.mods.isLeftButtonDown()) return;
    finishWheel();
    if (e.mods.isAltDown()) return changeOnce (details.initial);

    dragging = true;
    dragOwner = this;
    valueBeforeDrag = value;
    drag.begin (fraction());
    if (onBegin) onBegin();
    repaint();
}

void ValueControl::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;

    // The pointer hides and comes back to where it was, so a long drag never runs out of screen.
    e.source.enableUnboundedMouseMovement (true);
    const double distance = dragsHorizontally() ? e.position.x - e.mouseDownPosition.x : e.mouseDownPosition.y - e.position.y;
    const double wanted = drag.move (distance / details.travel, e.mods.isShiftDown());
    const bool rests = details.detent && ! e.mods.isShiftDown() && std::abs (wanted - details.range.convertTo0to1 (*details.detent)) * details.travel < 4.0;
    change (rests ? *details.detent : details.range.convertFrom0to1 (wanted));
}

void ValueControl::mouseUp (const juce::MouseEvent&)            { finishDrag (true); }
void ValueControl::mouseDoubleClick (const juce::MouseEvent& e) 
{
    if (! isEnabled() || e.mods.isAltDown()) return;
    if (details.resetsOnDoubleClick) changeOnce (details.initial); else showEditor();
}

void ValueControl::finishDrag (bool shouldKeep)
{
    if (! dragging) return;
    dragging = false;
    dragOwner = nullptr;
    if (! shouldKeep) value = valueBeforeDrag;
    repaint();
    if (onEnd) onEnd (shouldKeep);
}

void ValueControl::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    // Scrolling a panel must not change the values that pass under the pointer.
    if (! isEnabled() || dragging || juce::Time::getMillisecondCounter() - enteredAt < 150)
        return juce::Component::mouseWheelMove (e, wheel);

    if (wheelEdit == nullptr)
    {
        finishWheelEdit();
        wheelEdit = std::make_unique<WheelEdit> (*this);
        if (onBegin) onBegin();
        wheelOwner = this;              // only now, as whoever begins a change ends every other one first
    }

    const double notches = WheelTurn (wheel).up * 4.0;
    const double by = juce::jmax (0.01, details.range.interval / (details.range.end - details.range.start)) * (e.mods.isShiftDown() ? 0.1 : 1.0);
    change (details.range.convertFrom0to1 (juce::jlimit (0.0, 1.0, fraction() + notches * by)));
    if (wheelEdit != nullptr) wheelEdit->turned();
}

void ValueControl::finishWheel()
{
    if (wheelOwner == this) wheelOwner = nullptr;
    if (const auto finished = std::move (wheelEdit); finished != nullptr && onEnd) onEnd (true);
}

bool ValueControl::keyPressed (const juce::KeyPress& key)
{
    if (dragging && key == juce::KeyPress::escapeKey)   { finishDrag (false); return true; }
    if (! hasKeyboardFocus (false) || ! isEnabled())    return false;

    const double by = key.getModifiers().isShiftDown() ? 0.001 : 0.01;
    const auto code = key.getKeyCode();
    if (code == juce::KeyPress::upKey || code == juce::KeyPress::rightKey)      step (by);
    else if (code == juce::KeyPress::downKey || code == juce::KeyPress::leftKey) step (-by);
    else if (code == juce::KeyPress::homeKey)                                   changeOnce (details.range.start);
    else if (code == juce::KeyPress::endKey)                                    changeOnce (details.range.end);
    else if (code == juce::KeyPress::returnKey)                                 showEditor();
    else return false;
    return true;
}

//==============================================================================
void ValueControl::showEditor()
{
    finishDrag (true);
    focusedBefore = juce::Component::getCurrentlyFocusedComponent();
    editor = std::make_unique<juce::TextEditor>();
    editor->setFont (fontFor (editorStyle()));
    editor->setJustification (juce::Justification::centred);
    editor->setText (text(), false);
    offered = editor->getText();
    editor->selectAll();
    editor->onReturnKey = [this] { closeEditor (true); };
    editor->onEscapeKey = [this] { closeEditor (false); };
    editor->onFocusLost = [this] { closeEditor (true); };

    // A small knob has no room for text, so the field may be wider than the control.
    auto* parent = getParentComponent();
    if (parent == nullptr) return;
    auto place = editorBounds() + getPosition();
    place = place.withSizeKeepingCentre (juce::jmax (56, place.getWidth()), size::fieldHeight).constrainedWithin (parent->getLocalBounds());
    parent->addAndMakeVisible (*editor);
    editor->setBounds (place);
    editor->grabKeyboardFocus();
}

void ValueControl::closeEditor (bool shouldKeep)
{
    if (editor == nullptr) return;
    shouldKeep = shouldKeep && editor->getText() != offered;        // which may be rounded
    const auto typed = editor->getText().replace (juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")), "-");

    if (shouldKeep)
    {
        std::optional<double> v;
        if (details.read) v = details.read (typed);
        else if (typed.containsAnyOf ("0123456789")) v = typed.getDoubleValue();
        if (typed.containsIgnoreCase ("inf") || typed.containsChar (0x221e)) v = details.range.start;

        if (! v)
        {
            editor->setColour (juce::TextEditor::focusedOutlineColourId, color::record);
            editor->repaint();
            if (editor->hasKeyboardFocus (false)) return;
        }
        else
        {
            changeOnce (juce::jlimit (details.range.start, details.range.end, *v));
        }
    }

    // The editor is still on the stack when it reports that focus has gone.
    juce::MessageManager::callAsync ([old = std::shared_ptr<juce::TextEditor> (std::move (editor)), before = focusedBefore]() mutable
    {
        const bool hadFocus = old->hasKeyboardFocus (false);
        if (hadFocus && before != nullptr) before->grabKeyboardFocus();
        old.reset();
    });
}

Hint ValueControl::hintAt (juce::Point<int>, juce::ModifierKeys mods)
{
    if (mods.isShiftDown() && ! dragging) return { details.name + ", " + text(), { { "Drag", "Fine" }, { "Wheel", "Fine" } } };
    if (mods.isAltDown() && ! dragging)   return { details.name + ", " + text(), { { "Click", "Reset" } } };
    if (details.resetsOnDoubleClick)      return { details.name + ", " + text(), { { "Drag", "Change" }, { "Shift drag", "Fine" }, { "Double click", "Reset" }, { "Right click", "Menu" } } };
    return { details.name + ", " + text(), { { "Drag", "Change" }, { "Shift drag", "Fine" }, { "Double click", "Type" }, { "Alt click", "Reset" } } };
}

/** Two points of a curve, joined. */
void ValueControl::drawAutomationMark (juce::Graphics& g, juce::Point<float> center)
{
    const auto from = center.translated (-3.0f, 1.5f), to = center.translated (3.0f, -1.5f);
    g.setColour (color::select);
    g.drawLine ({ from, to }, 1.2f);
    for (auto p : { from, to }) g.fillEllipse (juce::Rectangle<float> (3.0f, 3.0f).withCentre (p));
}
}
