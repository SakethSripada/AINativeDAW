#include "LookAndFeel.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
LookAndFeel::LookAndFeel()
{
    setColourScheme ({ colour::panel, colour::canvas, colour::raised, colour::outline, colour::text, colour::control, colour::ink, colour::on, colour::text });

    setColour (juce::TextEditor::backgroundColourId, colour::canvas);
    setColour (juce::TextEditor::textColourId, colour::text);
    setColour (juce::TextEditor::highlightColourId, colour::on);
    setColour (juce::TextEditor::highlightedTextColourId, colour::ink);
    setColour (juce::TextEditor::outlineColourId, colour::outline);
    setColour (juce::TextEditor::focusedOutlineColourId, colour::on);
    setColour (juce::CaretComponent::caretColourId, colour::text);
    setColour (juce::PopupMenu::backgroundColourId, colour::raised);
    setColour (juce::TextButton::buttonColourId, colour::control);
    setColour (juce::TextButton::textColourOffId, colour::text);
    setColour (juce::ComboBox::backgroundColourId, colour::raised);
    setColour (juce::ComboBox::outlineColourId, colour::outline);
    setColour (juce::ListBox::backgroundColourId, colour::canvas);
    setColour (juce::AlertWindow::backgroundColourId, colour::raised);
    setColour (juce::AlertWindow::outlineColourId, colour::edge);
    setColour (juce::ResizableWindow::backgroundColourId, colour::edge);
    setDefaultLookAndFeel (this);
}

LookAndFeel::~LookAndFeel()     { setDefaultLookAndFeel (nullptr); }

juce::Typeface::Ptr LookAndFeel::getTypefaceForFont (const juce::Font& font)
{
    // Anything that asks for the default font gets the interface's own.
    if (font.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return fontFor (font.isBold() ? TextStyle::strong : TextStyle::body).getTypefacePtr();

    return LookAndFeel_V4::getTypefaceForFont (font);
}

//==============================================================================
juce::Font LookAndFeel::getPopupMenuFont()      { return fontFor (TextStyle::body); }

void LookAndFeel::drawPopupMenuBackgroundWithOptions (juce::Graphics& g, int, int, const juce::PopupMenu::Options&)
{
    g.fillAll (colour::raised);
    g.setColour (colour::edge);
    g.drawRect (g.getClipBounds(), 1);
}

void LookAndFeel::getIdealPopupMenuItemSizeWithOptions (const juce::String& text, bool isSeparator, int standardHeight, int& width, int& height, const juce::PopupMenu::Options&)
{
    height = isSeparator ? 9 : standardHeight > 0 ? standardHeight : 24;
    width = isSeparator ? 50 : juce::jmax (120, juce::roundToInt (textWidth (text, TextStyle::body)) + 60);
}

void LookAndFeel::drawPopupMenuItemWithOptions (juce::Graphics& g, const juce::Rectangle<int>& area, bool isHighlighted, const juce::PopupMenu::Item& item, const juce::PopupMenu::Options&)
{
    if (item.isSeparator)
    {
        g.setColour (colour::outline);
        g.fillRect (area.withSizeKeepingCentre (area.getWidth(), 1));
        return;
    }

    const bool isLit = isHighlighted && item.isEnabled;

    if (isLit)
    {
        g.setColour (colour::on);
        g.fillRect (area);
    }

    auto content = area.reduced (10, 0);
    const auto text = ! item.isEnabled ? colour::textOff : isLit ? colour::ink : colour::text;
    const auto iconArea = content.removeFromLeft (14).withSizeKeepingCentre (14, 14).toFloat();
    content.removeFromLeft (8);

    if (item.image != nullptr)
        item.image->drawAt (g, iconArea.getX(), iconArea.getY(), item.isEnabled ? 1.0f : 0.4f);
    else if (item.isTicked)
    {
        g.setColour (text);
        drawIcon (g, Icon::check, iconArea, 14.0f);
    }

    if (item.subMenu != nullptr)
    {
        g.setColour (isLit ? colour::ink : colour::text3);
        drawIcon (g, Icon::chevronRight, content.removeFromRight (12).toFloat(), 12.0f);
    }

    if (item.shortcutKeyDescription.isNotEmpty())
    {
        g.setColour (isLit ? colour::ink : colour::text3);
        drawText (g, item.shortcutKeyDescription, TextStyle::body, content, juce::Justification::centredRight);
    }

    g.setColour (item.colour.isTransparent() || isLit || ! item.isEnabled ? text : item.colour);
    drawText (g, item.text, TextStyle::body, content);
}

//==============================================================================
void LookAndFeel::drawMenuBarBackground (juce::Graphics& g, int, int, bool, juce::MenuBarComponent&)   { g.fillAll (colour::panel); }
juce::Font LookAndFeel::getMenuBarFont (juce::MenuBarComponent&, int, const juce::String&)            { return fontFor (TextStyle::body); }
int LookAndFeel::getMenuBarItemWidth (juce::MenuBarComponent&, int, const juce::String& text)         { return juce::roundToInt (textWidth (text, TextStyle::body)) + 16; }

void LookAndFeel::drawMenuBarItem (juce::Graphics& g, int width, int height, int, const juce::String& text, bool isOver, bool isOpen, bool, juce::MenuBarComponent&)
{
    if (isOpen || isOver)
    {
        g.setColour (isOpen ? colour::on : colour::control);
        g.fillRoundedRectangle (juce::Rectangle<int> (width, height).reduced (0, 3).toFloat(), size::radiusControl);
    }

    g.setColour (isOpen ? colour::ink : isOver ? colour::text : colour::text2);
    drawText (g, text, TextStyle::body, { width, height }, juce::Justification::centred);
}

//==============================================================================
namespace
{
/** "Name<tab>Shortcut<newline>Explanation"; the last two are optional. */
struct TooltipText
{
    juce::String name, shortcut, explanation;

    explicit TooltipText (const juce::String& tip)
    {
        const auto first = tip.upToFirstOccurrenceOf ("\n", false, false);
        name = first.upToFirstOccurrenceOf ("\t", false, false);
        shortcut = first.fromFirstOccurrenceOf ("\t", false, false);
        explanation = tip.fromFirstOccurrenceOf ("\n", false, false);
    }
};
}

juce::Rectangle<int> LookAndFeel::getTooltipBounds (const juce::String& tip, juce::Point<int> pointer, juce::Rectangle<int> parent)
{
    const TooltipText t (tip);
    const auto first = textWidth (t.name, TextStyle::strong) + (t.shortcut.isEmpty() ? 0.0f : 6.0f + textWidth (t.shortcut, TextStyle::body));
    const int width = juce::roundToInt (juce::jmax (first, textWidth (t.explanation, TextStyle::body))) + 17;
    const int height = t.explanation.isEmpty() ? 22 : 38;
    return juce::Rectangle<int> (pointer.x - width / 2, pointer.y + 18, width, height).constrainedWithin (parent);
}

void LookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& tip, int width, int height)
{
    const TooltipText t (tip);
    g.fillAll (colour::on);
    auto area = juce::Rectangle<int> (width, height).reduced (8, 3);
    auto line = area.removeFromTop (16);
    g.setColour (colour::ink);
    drawText (g, t.name, TextStyle::strong, line);
    line.removeFromLeft (juce::roundToInt (textWidth (t.name, TextStyle::strong)) + 6);
    drawText (g, t.explanation, TextStyle::body, area);
    g.setColour (colour::ink.withAlpha (0.6f));
    drawText (g, t.shortcut, TextStyle::body, line);
}

//==============================================================================
void LookAndFeel::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor& e)
{
    g.setColour (e.findColour (juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle (juce::Rectangle<int> (width, height).toFloat(), size::radiusControl);
}

void LookAndFeel::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& e)
{
    const bool isActive = e.hasKeyboardFocus (true);
    g.setColour (e.findColour (isActive ? juce::TextEditor::focusedOutlineColourId : juce::TextEditor::outlineColourId));
    g.drawRoundedRectangle (juce::Rectangle<int> (width, height).toFloat().reduced (isActive ? 0.75f : 0.5f), size::radiusControl, isActive ? 1.5f : 1.0f);
}

void LookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height, bool isVertical, int thumbStart, int thumbSize, bool isOver, bool isDown)
{
    if (thumbSize <= 0) return;
    const int thickness = isOver || isDown ? 10 : 6;
    const auto thumb = isVertical ? juce::Rectangle<int> (x + width - thickness - 2, thumbStart, thickness, thumbSize)
                                  : juce::Rectangle<int> (thumbStart, y + height - thickness - 2, thumbSize, thickness);
    g.setColour (isDown ? colour::outlineHover : colour::thumb);
    g.fillRoundedRectangle (thumb.toFloat(), (float) thickness / 2.0f);
}

//==============================================================================
juce::Font LookAndFeel::getTextButtonFont (juce::TextButton&, int)     { return fontFor (TextStyle::body); }
juce::Font LookAndFeel::getComboBoxFont (juce::ComboBox&)              { return fontFor (TextStyle::body); }
juce::Font LookAndFeel::getLabelFont (juce::Label&)                    { return fontFor (TextStyle::body); }
juce::Font LookAndFeel::getAlertWindowTitleFont()                      { return fontFor (TextStyle::title); }
juce::Font LookAndFeel::getAlertWindowMessageFont()                    { return fontFor (TextStyle::body); }
juce::Font LookAndFeel::getAlertWindowFont()                           { return fontFor (TextStyle::body); }
}
