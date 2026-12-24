#pragma once

#include "ui/controls/Choice.h"
#include "ui/controls/Knob.h"
#include "ui/devices/ParameterText.h"
#include "ui/devices/ShownDevice.h"
#include "ui/modulation/Targets.h"

/** Controls that edit one parameter of a device each. */
namespace daw::ui
{
class ParameterControl : public juce::Component, public ModulationTarget
{
public:
    ParameterControl (ShownDevice&, std::string_view id, juce::String label);

    /** Once per frame while it can be seen: shows what the device has now. */
    virtual void refresh() = 0;

    const std::string id;

    std::optional<AutomationKey> modulationKey() const override     { return {}; }

protected:
    ShownDevice& device;
    const int index;
    juce::String label;

    const dsp::ParameterInfo& info() const      { return device.info (index); }
    float value() const                         { return device.value (index); }
    std::optional<AutomationKey> keyIfMovable() const       { return info().automatable ? std::optional (AutomationKey { device.ref, id }) : std::nullopt; }
    void show (ValueControl& c) const           { c.setValue (value()); showMovement (c, device.parameter (index)); }
    void showMenu (std::function<void()> type);
};

/** Reset, copy, paste and the name for scripts. `type` opens a field to type the value in. */
juce::PopupMenu parameterMenu (ShownDevice&, int index, std::function<void()> type = {});

/** Reports the edits of a control to the session as one undo step each. */
void connect (ValueControl&, ShownDevice&, int index);

/** A knob with its name and value below. */
class ParameterKnob final : public ParameterControl
{
public:
    static constexpr int cellWidth = 54, cellHeight = 62;

    /** From the top of a knob to the middle of its name. Knobs of different size stand on one line by this. */
    static int nameLine (Knob::Size s)          { return (int) s + (isLarge (s) ? 12 : 9); }
    static int heightFor (Knob::Size s)         { return nameLine (s) + (isLarge (s) ? 22 : 19); }

    ParameterKnob (ShownDevice&, std::string_view id, juce::String label, Knob::Size = Knob::Size::normal);

    void refresh() override;
    void setArcColor (juce::Colour c)           { knob.setArcColor (c); }
    const juce::String& name() const            { return label; }
    void setLabel (const juce::String& l)       { if (label != l) { label = l; repaint(); } }
    void setFaceSize (Knob::Size);
    Knob& face()                                { return knob; }
    std::optional<AutomationKey> modulationKey() const override     { return keyIfMovable(); }

    /** Another row for the menu of the right mouse button. */
    std::function<void (juce::PopupMenu&)> extendMenu;

    void paint (juce::Graphics&) override;
    void resized() override                     { knob.setBounds (getLocalBounds().withHeight ((int) knobSize + 2)); }
    void enablementChanged() override           { knob.setEnabled (isEnabled()); repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override    { if (isEnabled()) knob.showEditor(); }

private:
    Knob::Size knobSize;
    Knob knob;
    juce::String shownText;

    static bool isLarge (Knob::Size s)          { return s >= Knob::Size::large; }
    juce::Rectangle<int> textArea() const       { return getLocalBounds().withTrimmedTop ((int) knobSize + 2); }
};

/** A name on the left and a menu of choices on the right, or the menu alone without a name. */
class ParameterChoice final : public ParameterControl
{
public:
    static constexpr int height = size::controlHeight;

    ParameterChoice (ShownDevice&, std::string_view id, juce::String label);

    void refresh() override;
    void setLabelWidth (int w)                  { labelWidth = w; resized(); }

    void paint (juce::Graphics&) override;
    void resized() override                     { dropdown.setBounds (getLocalBounds().withTrimmedLeft (labelWidth)); }
    void enablementChanged() override           { dropdown.setEnabled (isEnabled()); repaint(); }

private:
    Dropdown dropdown;
    int labelWidth = 0;
};

/** All choices side by side, for the one that gives a device its character. */
class ParameterSegments final : public ParameterControl
{
public:
    static constexpr int height = 24;

    ParameterSegments (ShownDevice&, std::string_view id, juce::String label);

    void refresh() override                     { segments.setSelected (juce::roundToInt (value())); }
    void resized() override                     { segments.setBounds (getLocalBounds()); }
    void enablementChanged() override           { segments.setEnabled (isEnabled()); }

private:
    Segmented segments;
};

/** A button for something that is on or off. */
class ParameterSwitch final : public ParameterControl
{
public:
    ParameterSwitch (ShownDevice&, std::string_view id, juce::String label);

    void refresh() override;
    /** Says Off while it is off, for one whose name stands elsewhere. */
    void setSaysState()                         { saysState = true; refresh(); }
    int idealWidth() const                      { return button.idealWidth() + 4; }
    /** In the color of the device instead of bone, for what belongs to its character. */
    void setOnColor (juce::Colour c)            { button.setOnColor (c); }
    void resized() override                     { button.setBounds (getLocalBounds()); }
    void enablementChanged() override           { button.setEnabled (isEnabled()); }

private:
    Button button;
    bool saysState = false;
};

/** A bar with the name on it, filled up to the value. For long lists of parameters. */
class SliderBar : public ValueControl
{
public:
    /** One for values to both sides of 0 is filled from its middle. */
    explicit SliderBar (ValueSpec s, bool startsInMiddle = false) : ValueControl (std::move (s)), isBipolar (startsInMiddle) {}

    void resized() override                     { setTravel (juce::jmax (1, getWidth())); }
    void paint (juce::Graphics&) override;
    bool dragsHorizontally() const override     { return true; }
    void setTint (juce::Colour c)               { tint = c; repaint(); }        // of the device that it belongs to

private:
    const bool isBipolar;
    juce::Colour tint;
};

class ParameterSlider final : public ParameterControl
{
public:
    static constexpr int height = 20;

    ParameterSlider (ShownDevice&, std::string_view id, juce::String label);

    void setTint (juce::Colour c)               { bar.setTint (c); }
    void refresh() override                     { show (bar); }
    std::optional<AutomationKey> modulationKey() const override     { return keyIfMovable(); }
    void resized() override                     { bar.setBounds (getLocalBounds()); }

private:
    SliderBar bar;
};
}
