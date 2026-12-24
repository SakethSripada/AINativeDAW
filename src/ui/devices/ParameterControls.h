#pragma once

#include "ui/controls/Choice.h"
#include "ui/controls/Knob.h"
#include "ui/devices/ParameterText.h"
#include "ui/devices/ShownDevice.h"

/** Controls that edit one parameter of a device each. */
namespace daw::ui
{
class ParameterControl : public juce::Component
{
public:
    ParameterControl (ShownDevice&, std::string_view id, juce::String label);

    /** Once per frame while it can be seen: shows what the device has now. */
    virtual void refresh() = 0;

    const std::string id;

protected:
    ShownDevice& device;
    const int index;
    juce::String label;

    const dsp::ParameterInfo& info() const      { return device.info (index); }
    float value() const                         { return device.value (index); }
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

    ParameterKnob (ShownDevice&, std::string_view id, juce::String label);

    void refresh() override;
    void setArcColour (juce::Colour c)          { knob.setArcColour (c); }
    const juce::String& name() const            { return label; }
    void setLabel (const juce::String& l)       { if (label != l) { label = l; repaint(); } }
    Knob& face()                                { return knob; }

    /** Another row for the menu of the right mouse button. */
    std::function<void (juce::PopupMenu&)> extendMenu;

    void paint (juce::Graphics&) override;
    void resized() override                     { knob.setBounds (getLocalBounds().withHeight (36)); }
    void enablementChanged() override           { knob.setEnabled (isEnabled()); repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override    { if (isEnabled()) knob.showEditor(); }

private:
    Knob knob;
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
    void enablementChanged() override           { dropdown.setEnabled (isEnabled()); }

private:
    Dropdown dropdown;
    int labelWidth = 0;
};

/** A button for something that is on or off. */
class ParameterSwitch final : public ParameterControl
{
public:
    ParameterSwitch (ShownDevice&, std::string_view id, juce::String label);

    void refresh() override                     { button.setToggleState (value() > 0.5f, juce::dontSendNotification); }
    int idealWidth() const                      { return button.idealWidth() + 4; }
    void resized() override                     { button.setBounds (getLocalBounds()); }
    void enablementChanged() override           { button.setEnabled (isEnabled()); }

private:
    Button button;
};

/** A bar with the name on it, filled up to the value. For long lists of parameters. */
class SliderBar final : public ValueControl
{
public:
    explicit SliderBar (ValueSpec s) : ValueControl (std::move (s)) {}

    void resized() override                     { setTravel (juce::jmax (1, getWidth())); }
    void paint (juce::Graphics&) override;
    bool dragsHorizontally() const override     { return true; }
};

class ParameterSlider final : public ParameterControl
{
public:
    static constexpr int height = 20;

    ParameterSlider (ShownDevice&, std::string_view id, juce::String label);

    void refresh() override                     { bar.setValue (value()); }
    void resized() override                     { bar.setBounds (getLocalBounds()); }

private:
    SliderBar bar;
};
}
