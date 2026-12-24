#include "TimeBox.h"
#include "ui/theme/Icons.h"

namespace daw::ui
{
TimeBox::Field::Field (ValueSpec s, juce::Colour c) : ValueControl (std::move (s)), lit (c.interpolatedWith (juce::Colours::white, 0.35f)) {}

void TimeBox::Field::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds();
    drawSunk (g, area.toFloat(), size::radiusSheet, isMouseOverOrDragging() && isEnabled() ? juce::Colour (0xff171a21) : juce::Colour (0xff111319));
    const auto quiet = isEnabled() ? color::text2 : color::textOff;

    if (isLarge())
    {
        g.setColour (quiet);
        drawText (g, label, TextStyle::small, area.withTrimmedLeft (12).withTrimmedTop (5).withHeight (16));
        const auto middle = area.withTrimmedTop (22).withTrimmedBottom (20);
        const auto word = text();
        g.setColour (isEnabled() ? lit : color::textOff);
        drawText (g, word, textWidth (word, TextStyle::readout) <= (float) middle.getWidth() - 48.0f ? TextStyle::readout : TextStyle::title, middle.reduced (22, 0), juce::Justification::centred);
        g.setColour (isEnabled() ? color::text3 : color::textOff);
        drawText (g, below, TextStyle::small, area.withTrimmedTop (area.getHeight() - 20).withHeight (14), juce::Justification::centred);
        drawIcon (g, Icon::chevronLeft, middle.withWidth (26).toFloat(), 12.0f);
        drawIcon (g, Icon::chevronRight, middle.withTrimmedLeft (middle.getWidth() - 26).toFloat(), 12.0f);
    }
    else
    {
        g.setColour (quiet);
        drawText (g, label, TextStyle::small, area.withHeight (20).withTrimmedTop (4), juce::Justification::centred);
        g.setColour (isEnabled() ? lit : color::textOff);
        drawText (g, text(), TextStyle::strong, area.withTrimmedTop (20).withTrimmedBottom (4), juce::Justification::centred);
    }

    if (isAutomated()) drawAutomationMark (g, { (float) area.getWidth() - 8.0f, 8.0f });
    drawFocusRing (g, *this, area.toFloat(), size::radiusSheet);
}

void TimeBox::Field::mouseDown (const juce::MouseEvent& e)
{
    const int direction = e.mods.isPopupMenu() || e.mods.isAltDown() ? 0 : arrowAt (e.x);
    isOnArrow = direction != 0 && isEnabled();
    if (! isOnArrow) return ValueControl::mouseDown (e);
    finishWheelEdit();
    onArrow (direction);
}

void TimeBox::Field::mouseDrag (const juce::MouseEvent& e)          { if (! isOnArrow) ValueControl::mouseDrag (e); }
void TimeBox::Field::mouseUp (const juce::MouseEvent& e)            { if (! std::exchange (isOnArrow, false)) ValueControl::mouseUp (e); }
void TimeBox::Field::mouseDoubleClick (const juce::MouseEvent& e)   { if (arrowAt (e.x) == 0) ValueControl::mouseDoubleClick (e); }

//==============================================================================
TimeBox::TimeBox (ShownDevice& d, std::string_view parameter, juce::String l) : ParameterControl (d, parameter, l), field (parameterSpec (info(), label), d.color())
{
    addAndMakeVisible (field);
    field.label = std::move (l);
    field.setTooltip (toJuce (info().name) + "\n" + toJuce (info().description) + " In commands: " + toJuce (id) + ".");
    connect (field, device, index);
    field.onMenu = [this] { showMenu ([this] { field.showEditor(); }); };
    field.onArrow = [this] (int direction)
    {
        // The next choice, or a hundredth of the way for a time.
        const auto& p = info();
        const auto range = parameterSpec (p, {}).range;
        const double now = value(), next = p.choices.empty() ? range.convertFrom0to1 (juce::jlimit (0.0, 1.0, range.convertTo0to1 (now) + direction * 0.01)) : juce::jlimit ((double) p.min, (double) p.max, now + direction);
        if (next != now) device.set (id, next);
    };
    refresh();
}

void TimeBox::refresh()                                     { show (field); }
void TimeBox::setBelow (const juce::String& text)           { if (field.below != text) { field.below = text; field.repaint(); } }
void TimeBox::setLabel (const juce::String& text)           { if (field.label != text) { field.label = text; field.repaint(); } }
}
