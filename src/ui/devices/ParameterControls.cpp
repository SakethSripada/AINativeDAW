#include "ParameterControls.h"
#include "ui/modulation/ModulationActions.h"
#include "ui/support/PointerMenu.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
ParameterControl::ParameterControl (ShownDevice& d, std::string_view name, juce::String l) : id (name), device (d), index (d.indexOf (name)), label (std::move (l)) {}

void ParameterControl::showMenu (std::function<void()> type)
{
    parameterMenu (device, index, std::move (type)).showMenuAsync (menuAtPointer().withMinimumWidth (180).withStandardItemHeight (24));
}

juce::PopupMenu parameterMenu (ShownDevice& device, int index, std::function<void()> type)
{
    const auto& info = device.info (index);
    const auto name = toJuce (device.ref.toString()) + "." + toJuce (info.id);
    const auto clipboard = juce::SystemClipboard::getTextFromClipboard().trim();
    const auto pasted = clipboard.length() < 40 ? parameterSpec (info, {}).read (clipboard) : std::nullopt;

    juce::PopupMenu menu;
    if (type) menu.addItem ("Type value", std::move (type));
    menu.addItem ("Reset to " + parameterText (info, info.defaultValue), [&device, &info] { device.set (info.id, info.defaultValue); });
    if (info.automatable)
        menu.addItem ("Show automation", [&device, &info] { if (auto& show = device.workspace.onShowAutomation) show ({ device.ref, std::string (info.id) }); });
    menu.addSeparator();
    menu.addItem ("Copy value", [&device, &info, index] { juce::SystemClipboard::copyTextToClipboard (parameterText (info, device.value (index))); });
    menu.addItem ("Paste value", pasted.has_value(), false, [&device, &info, pasted] { device.set (info.id, *pasted); });
    menu.addItem ("Copy name for scripts, " + name, [name] { juce::SystemClipboard::copyTextToClipboard (name); });
    if (info.automatable) addMovementTo (menu, device.workspace, { device.ref, std::string (info.id) });
    return menu;
}

namespace
{
/** What it does, and what it is called where one has to write it. The name on a face can be another. */
juce::String tooltipFor (const dsp::ParameterInfo& info)    { return toJuce (info.description) + " In commands: " + toJuce (info.id) + "."; }
}

void connect (ValueControl& control, ShownDevice& device, int index)
{
    const auto id = std::string (device.info (index).id);
    control.onBegin = [&device, &control] { device.begin (control.spec().name); };
    control.onChange = [&device, id] (double v) { device.change ({ { id, v } }); };
    control.onEnd = [&device] (bool shouldKeep) { device.end (shouldKeep); };
}

//==============================================================================
ParameterKnob::ParameterKnob (ShownDevice& d, std::string_view name, juce::String l, Knob::Size size)
    : ParameterControl (d, name, std::move (l)), knobSize (size), knob (parameterSpec (info(), label), size, info().min < 0 && info().max > 0 && info().choices.empty())
{
    addAndMakeVisible (knob);
    knob.setCap (device.look().cap);
    knob.setTooltip (tooltipFor (info()));
    connect (knob, device, index);

    knob.onMenu = [this]
    {
        auto menu = parameterMenu (device, index, [this] { knob.showEditor(); });
        if (extendMenu) extendMenu (menu);
        menu.showMenuAsync (menuAtPointer().withMinimumWidth (180).withStandardItemHeight (24));
    };

    refresh();
}

void ParameterKnob::refresh()
{
    show (knob);

    // While a hand turns it, the knob itself has the value already.
    if (auto now = knob.text(); std::exchange (shownText, now) != now) repaint (textArea());
}

void ParameterKnob::setFaceSize (Knob::Size s)
{
    if (std::exchange (knobSize, s) == s) return;
    knob.setFaceSize (s);
    resized();
    repaint();
}

void ParameterKnob::paint (juce::Graphics& g)
{
    const bool large = isLarge (knobSize);
    const auto line = getLocalBounds().withHeight (large ? 14 : 13).withY (nameLine (knobSize) - 7);
    g.setColour (! isEnabled() ? color::textOff : large ? color::text : color::text2);
    drawText (g, label, large ? TextStyle::strong : TextStyle::small, line, juce::Justification::centred);
    g.setColour (isEnabled() ? color::text : color::textOff);
    drawText (g, knob.text(), TextStyle::body, line.translated (0, line.getHeight()), juce::Justification::centred);
}

//==============================================================================
ParameterChoice::ParameterChoice (ShownDevice& d, std::string_view name, juce::String l)
    : ParameterControl (d, name, std::move (l)), dropdown (label.isNotEmpty() ? label : toJuce (info().name))
{
    addAndMakeVisible (dropdown);
    if (label.isNotEmpty()) labelWidth = juce::roundToInt (textWidth (label, TextStyle::body)) + 8;

    std::vector<Dropdown::Item> items;
    for (std::size_t i = 0; i < info().choices.size(); ++i) items.push_back ({ (int) i + 1, toJuce (info().choices[i]) });

    if (const auto groups = info().groups; ! groups.empty())
    {
        const auto groupOf = [&] (const Dropdown::Item& item) { return groups[(std::size_t) item.id - 1]; };
        std::ranges::stable_sort (items, {}, groupOf);
        for (std::size_t i = 1; i < items.size(); ++i) items[i].startsGroup = groupOf (items[i]) != groupOf (items[i - 1]);
    }

    dropdown.setItems (std::move (items));
    dropdown.setTooltip (tooltipFor (info()));
    dropdown.onChange = [this] (int item) { device.set (id, item - 1); };
    refresh();
}

void ParameterChoice::refresh()     { dropdown.setSelected (juce::roundToInt (value()) + 1); }

void ParameterChoice::paint (juce::Graphics& g)
{
    g.setColour (isEnabled() ? color::text2 : color::textOff);
    drawText (g, label, TextStyle::body, getLocalBounds().withWidth (labelWidth - 4));
}

//==============================================================================
namespace
{
std::vector<Segmented::Option> optionsOf (const dsp::ParameterInfo& info)
{
    std::vector<Segmented::Option> options;
    for (auto c : info.choices) options.push_back ({ Icon::none, toJuce (c), toJuce (c), {} });
    return options;
}
}

ParameterSegments::ParameterSegments (ShownDevice& d, std::string_view name, juce::String l)
    : ParameterControl (d, name, std::move (l)), segments (label.isNotEmpty() ? label : toJuce (info().name), optionsOf (info()))
{
    addAndMakeVisible (segments);
    segments.setChosenFace (device.look().face());
    segments.setFillsWidth (true);
    segments.setTooltip (tooltipFor (info()));
    segments.onChange = [this] (int choice) { device.set (id, choice); };
    refresh();
}

//==============================================================================
ParameterSwitch::ParameterSwitch (ShownDevice& d, std::string_view name, juce::String l)
    : ParameterControl (d, name, l), button (toJuce (info().name), Icon::none, l, Button::Face::solid)
{
    addAndMakeVisible (button);
    button.setToggleable (true);
    button.setTooltip (tooltipFor (info()));
    button.onClick = [this] { device.set (id, value() > 0.5f ? 0.0 : 1.0); };
    refresh();
}

void ParameterSwitch::refresh()
{
    const bool isOn = value() > 0.5f;
    button.setToggleState (isOn, juce::dontSendNotification);
    if (const juce::String word (isOn ? "On" : "Off"); saysState && word != label)
    {
        label = word;
        button.setLabel (word);
    }
}

//==============================================================================
void SliderBar::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds();
    drawSunk (g, area.toFloat(), size::radiusItem);
    const auto lit = tint.isTransparent() ? color::value : color::well.interpolatedWith (tint, 0.30f);
    const auto fill = ! isEnabled() ? color::valueOff : isMouseOverOrDragging() ? lit.interpolatedWith (juce::Colours::white, 0.07f) : lit;
    const float end = std::round ((float) fraction() * (float) area.getWidth()), middle = std::round ((float) area.getWidth() * 0.5f);

    if (! isBipolar) drawValue (g, area.toFloat(), end, fill, size::radiusItem);
    else             fillRounded (g, juce::Rectangle<float>::leftTopRightBottom (std::min (end, middle), 0.0f, std::max (end, middle), (float) area.getHeight() - 1.0f), fill,
                                  size::radiusItem, end < middle ? leftCorners : rightCorners);

    if (const auto& moved = getMovement())
    {
        const auto line = area.toFloat().reduced (3.0f, 0.0f);
        const auto xOf = [&] (double f) { return line.getX() + (float) f * line.getWidth(); };
        g.setColour (color::modulation);
        g.fillRect (juce::Rectangle<float> (xOf (moved->from), line.getBottom() - 2.5f, xOf (moved->to) - xOf (moved->from), 1.2f));
        g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre ({ xOf (moved->now), line.getBottom() - 2.0f }));
    }

    if (isAutomated()) drawAutomationMark (g, { (float) area.getWidth() * 0.5f, (float) area.getBottom() - 4.0f });

    const auto shown = text();
    const int valueWidth = juce::jmin (area.getWidth() / 2, juce::roundToInt (textWidth (shown, TextStyle::small)) + 2);
    g.setColour (isEnabled() ? color::text : color::textOff);
    drawText (g, spec().name, TextStyle::small, area.withTrimmedLeft (6).withTrimmedRight (valueWidth + 10));
    drawText (g, shown, TextStyle::small, area.withTrimmedRight (6), juce::Justification::centredRight);
    drawFocusRing (g, *this, area.toFloat());
}

ParameterSlider::ParameterSlider (ShownDevice& d, std::string_view name, juce::String l) : ParameterControl (d, name, std::move (l)), bar (parameterSpec (info(), label), info().min < 0 && info().min == -info().max)
{
    addAndMakeVisible (bar);
    bar.setTint (device.color());
    bar.setTooltip (tooltipFor (info()));
    connect (bar, device, index);
    bar.onMenu = [this] { showMenu ([this] { bar.showEditor(); }); };
    refresh();
}
}
