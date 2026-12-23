#include "Choice.h"

namespace daw::ui
{
Segmented::Segmented (juce::String name, std::vector<Option> o) : options (std::move (o))
{
    setTitle (name);
}

int Segmented::widthOf (const Option& o) const
{
    const int text = o.label.isEmpty() ? 0 : juce::roundToInt (textWidth (o.label, TextStyle::strong));
    return 16 + text + (o.icon != Icon::none ? 13 : 0);
}

int Segmented::idealWidth() const
{
    int width = 4 + (int) options.size() - 1;
    for (auto& o : options) width += widthOf (o);
    return width;
}

int Segmented::optionAt (int x) const
{
    int right = 2;

    for (int i = 0; i < (int) options.size(); ++i)
        if (right += widthOf (options[(std::size_t) i]) + 1; x < right)
            return i;

    return (int) options.size() - 1;
}

void Segmented::setSelected (int index)
{
    if (std::exchange (selected, index) != index) repaint();
}

void Segmented::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    g.setColour (colour::canvas);
    g.fillRoundedRectangle (area, size::radiusControl);
    g.setColour (colour::outline);
    g.drawRoundedRectangle (area.reduced (0.5f), size::radiusControl, 1.0f);

    auto rest = getLocalBounds().reduced (2);

    for (int i = 0; i < (int) options.size(); ++i)
    {
        const auto& o = options[(std::size_t) i];
        const auto cell = rest.removeFromLeft (widthOf (o));
        rest.removeFromLeft (1);

        if (i == selected || i == hovered)
        {
            g.setColour (i != selected ? colour::control : isEnabled() ? colour::on : colour::textOff);
            g.fillRoundedRectangle (cell.toFloat(), size::radiusItem);
        }

        g.setColour (i == selected ? colour::ink : ! isEnabled() ? colour::textOff : i == hovered ? colour::text : colour::text2);
        if (o.icon != Icon::none) drawIcon (g, o.icon, (o.label.isEmpty() ? cell : cell.withWidth (24)).toFloat(), 13.0f);
        if (o.label.isNotEmpty()) drawText (g, o.label, i == selected ? TextStyle::strong : TextStyle::body, cell, juce::Justification::centred);
    }
}

void Segmented::mouseDown (const juce::MouseEvent& e)
{
    const int index = optionAt (e.x);
    if (index == selected || ! isEnabled()) return;
    setSelected (index);
    if (onChange) onChange (index);
}

void Segmented::mouseMove (const juce::MouseEvent& e)
{
    if (const int index = optionAt (e.x); isEnabled() && std::exchange (hovered, index) != index) repaint();
}

juce::String Segmented::getTooltip()
{
    if (hovered < 0 || options[(std::size_t) hovered].label.isNotEmpty()) return {};
    const auto& o = options[(std::size_t) hovered];
    return o.name + (o.shortcut.isEmpty() ? "" : "\t" + o.shortcut);
}

Hint Segmented::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const auto& o = options[(std::size_t) optionAt (p.x)];
    Hint hint { o.name, { { "Click", "Choose" } } };
    if (o.shortcut.isNotEmpty()) hint.actions.push_back ({ o.shortcut, "Shortcut" });
    return hint;
}

//==============================================================================
Dropdown::Dropdown (juce::String name)
{
    setName (name);
    setTitle (name);
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);
}

const Dropdown::Item* Dropdown::current() const
{
    for (auto& i : items) if (i.id == selected) return &i;
    return nullptr;
}

void Dropdown::setItems (std::vector<Item> i)       { items = std::move (i); repaint(); }
void Dropdown::setSelected (int id)                 { if (std::exchange (selected, id) != id) repaint(); }

void Dropdown::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    g.setColour (isOpen ? colour::on : colour::raised);
    g.fillRoundedRectangle (area, size::radiusControl);
    g.setColour (isMouseOver() ? colour::outlineHover : colour::outline);
    g.drawRoundedRectangle (area.reduced (0.5f), size::radiusControl, 1.0f);

    auto content = getLocalBounds().withTrimmedLeft (8).withTrimmedRight (4);
    g.setColour (isOpen ? colour::ink : colour::text3);
    drawIcon (g, Icon::chevronDown, content.removeFromRight (12).toFloat(), 12.0f);
    content.removeFromRight (4);

    g.setColour (! isEnabled() ? colour::textOff : isOpen ? colour::ink : colour::text);
    if (const auto* item = current()) drawText (g, item->text, isStrong ? TextStyle::strong : TextStyle::body, content);
    drawFocusRing (g, *this, area);
}

void Dropdown::mouseDown (const juce::MouseEvent&)  { if (isEnabled()) open(); }

bool Dropdown::keyPressed (const juce::KeyPress& key)
{
    if (! hasKeyboardFocus (false) || key != juce::KeyPress::returnKey) return false;
    open();
    return true;
}

void Dropdown::open()
{
    juce::PopupMenu menu;

    for (auto& i : items)
    {
        if (i.startsGroup) menu.addSeparator();
        juce::PopupMenu::Item row (i.text);
        row.itemID = i.id;
        row.isTicked = i.id == selected;

        if (! i.swatch.isTransparent())
        {
            auto swatch = std::make_unique<juce::DrawableRectangle>();
            swatch->setRectangle (juce::Rectangle<float> (3.0f, 3.0f, 8.0f, 8.0f));
            swatch->setFill (i.swatch);
            row.image = std::move (swatch);
        }

        menu.addItem (std::move (row));
    }

    if (extendMenu) extendMenu (menu);
    isOpen = true;
    repaint();

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withItemThatMustBeVisible (selected)
                            .withInitiallySelectedItem (selected).withMinimumWidth (getWidth()).withStandardItemHeight (24),
                        [safe = juce::Component::SafePointer (this)] (int id)
    {
        if (safe == nullptr) return;
        safe->isOpen = false;
        safe->repaint();
        if (id != 0 && std::any_of (safe->items.begin(), safe->items.end(), [=] (auto& i) { return i.id == id; })) safe->choose (id);
    });
}

void Dropdown::choose (int id)
{
    if (id == selected) return;
    setSelected (id);
    if (onChange) onChange (id);
}

void Dropdown::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const auto now = juce::Time::getMillisecondCounter();
    if (! isEnabled() || items.empty() || now - lastWheel < 60) return;
    lastWheel = now;

    int index = 0;
    while (index < (int) items.size() && items[(std::size_t) index].id != selected) ++index;
    index = juce::jlimit (0, (int) items.size() - 1, index + (wheel.deltaY > 0 ? -1 : 1));
    choose (items[(std::size_t) index].id);
}

Hint Dropdown::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    return { getName(), { { "Click", "Choose" }, { "Wheel", "Step" } } };
}
}
