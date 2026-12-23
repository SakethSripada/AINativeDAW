#include "ParameterControls.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
ParameterControl::ParameterControl (ShownDevice& d, std::string_view name, juce::String l) : id (name), device (d), index (d.indexOf (name)), label (std::move (l)) {}

void ParameterControl::showMenu (std::function<void()> type)
{
    parameterMenu (device, index, std::move (type)).showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24));
}

juce::PopupMenu parameterMenu (ShownDevice& device, int index, std::function<void()> type)
{
    const auto& info = device.info (index);
    const auto name = toJuce (deviceRef (device.number).toString()) + "." + toJuce (info.id);
    const auto clipboard = juce::SystemClipboard::getTextFromClipboard().trim();
    const auto pasted = clipboard.length() < 40 ? parameterSpec (info, {}).read (clipboard) : std::nullopt;

    juce::PopupMenu menu;
    if (type) menu.addItem ("Type value", std::move (type));
    menu.addItem ("Reset to " + parameterText (info, info.defaultValue), [&device, &info] { device.set (info.id, info.defaultValue); });
    if (info.automatable)
        menu.addItem ("Show automation", [&device, &info] { if (auto& show = device.workspace.onShowAutomation) show ({ deviceRef (device.number), std::string (info.id) }); });
    menu.addSeparator();
    menu.addItem ("Copy value", [&device, &info, index] { juce::SystemClipboard::copyTextToClipboard (parameterText (info, device.value (index))); });
    menu.addItem ("Paste value", pasted.has_value(), false, [&device, &info, pasted] { device.set (info.id, *pasted); });
    menu.addItem ("Copy name for scripts, " + name, [name] { juce::SystemClipboard::copyTextToClipboard (name); });
    return menu;
}

void connect (ValueControl& control, ShownDevice& device, int index)
{
    const auto id = std::string (device.info (index).id);
    control.onBegin = [&device, name = control.spec().name] { device.begin (name); };
    control.onChange = [&device, id] (double v) { device.change ({ { id, v } }); };
    control.onEnd = [&device] (bool shouldKeep) { device.end (shouldKeep); };
}

//==============================================================================
ParameterKnob::ParameterKnob (ShownDevice& d, std::string_view name, juce::String l)
    : ParameterControl (d, name, std::move (l)), knob (parameterSpec (info(), label), Knob::Size::large, info().min < 0 && info().max > 0 && info().choices.empty())
{
    addAndMakeVisible (knob);
    knob.setTooltip (toJuce (info().description));
    connect (knob, device, index);

    knob.onMenu = [this]
    {
        auto menu = parameterMenu (device, index, [this] { knob.showEditor(); });
        if (extendMenu) extendMenu (menu);
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24));
    };

    refresh();
}

void ParameterKnob::refresh()
{
    const double before = knob.getValue();
    knob.setValue (value());
    if (knob.getValue() != before) repaint (getLocalBounds().withTrimmedTop (36));
}

void ParameterKnob::paint (juce::Graphics& g)
{
    auto text = getLocalBounds().withTrimmedTop (36);
    g.setColour (isEnabled() ? colour::text2 : colour::textOff);
    drawText (g, label, TextStyle::small, text.removeFromTop (13), juce::Justification::centred);
    g.setColour (isEnabled() ? colour::text : colour::textOff);
    drawText (g, knob.text(), TextStyle::small, text.removeFromTop (13), juce::Justification::centred);
}

//==============================================================================
ParameterChoice::ParameterChoice (ShownDevice& d, std::string_view name, juce::String l)
    : ParameterControl (d, name, std::move (l)), dropdown (label.isNotEmpty() ? label : toJuce (info().name))
{
    addAndMakeVisible (dropdown);
    if (label.isNotEmpty()) labelWidth = juce::roundToInt (textWidth (label, TextStyle::body)) + 8;

    std::vector<Dropdown::Item> items;
    for (std::size_t i = 0; i < info().choices.size(); ++i) items.push_back ({ (int) i + 1, toJuce (info().choices[i]) });
    dropdown.setItems (std::move (items));
    dropdown.onChange = [this] (int item) { device.set (id, item - 1); };
    refresh();
}

void ParameterChoice::refresh()     { dropdown.setSelected (juce::roundToInt (value()) + 1); }

void ParameterChoice::paint (juce::Graphics& g)
{
    g.setColour (isEnabled() ? colour::text2 : colour::textOff);
    drawText (g, label, TextStyle::body, getLocalBounds().withWidth (labelWidth - 4));
}

//==============================================================================
ParameterSwitch::ParameterSwitch (ShownDevice& d, std::string_view name, juce::String l)
    : ParameterControl (d, name, l), button (toJuce (info().name), Icon::none, l, Button::Face::solid)
{
    addAndMakeVisible (button);
    button.setToggleable (true);
    button.setTooltip (toJuce (info().description));
    button.onClick = [this] { device.set (id, value() > 0.5f ? 0.0 : 1.0); };
    refresh();
}

//==============================================================================
void SliderBar::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds();
    g.setColour (colour::trough);
    g.fillRoundedRectangle (area.toFloat(), size::radiusItem);
    g.setColour (isMouseOverOrDragging() ? colour::controlHover.brighter (0.08f) : colour::controlHover);
    g.fillRoundedRectangle (area.toFloat().withWidth ((float) (fraction() * area.getWidth())), size::radiusItem);

    const auto shown = text();
    const int valueWidth = juce::jmin (area.getWidth() / 2, juce::roundToInt (textWidth (shown, TextStyle::small)) + 2);
    g.setColour (isEnabled() ? colour::text : colour::textOff);
    drawText (g, spec().name, TextStyle::small, area.withTrimmedLeft (6).withTrimmedRight (valueWidth + 10));
    drawText (g, shown, TextStyle::small, area.withTrimmedRight (6), juce::Justification::centredRight);
    drawFocusRing (g, *this, area.toFloat());
}

ParameterSlider::ParameterSlider (ShownDevice& d, std::string_view name, juce::String l) : ParameterControl (d, name, std::move (l)), bar (parameterSpec (info(), label))
{
    addAndMakeVisible (bar);
    bar.setTooltip (toJuce (info().description));
    connect (bar, device, index);
    bar.onMenu = [this] { showMenu ([this] { bar.showEditor(); }); };
    refresh();
}
}
