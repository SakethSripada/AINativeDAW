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
    const int needed = 16 + text + (o.icon != Icon::none ? 13 : 0);
    if (! fillsWidth) return needed;

    int all = 0;
    for (auto& other : options) all += 16 + (other.label.isEmpty() ? 0 : juce::roundToInt (textWidth (other.label, TextStyle::strong))) + (other.icon != Icon::none ? 13 : 0);
    const int left = getWidth() - 4 - ((int) options.size() - 1) - all, place = (int) (&o - options.data()), count = (int) options.size();
    return needed + (place + 1) * left / count - place * left / count;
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
    drawSunk (g, getLocalBounds().toFloat(), size::radiusControl);
    auto rest = getLocalBounds().reduced (2);       // the last line is the light under the well, as that of a cell is its shade

    for (int i = 0; i < (int) options.size(); ++i)
    {
        const auto& o = options[(std::size_t) i];
        const auto cell = rest.removeFromLeft (widthOf (o));
        rest.removeFromLeft (1);

        const auto flat = cell.toFloat().withTrimmedBottom (1.0f);
        if (i == selected && ! isEnabled()) fillRounded (g, flat, color::onButOff (color::on), size::radiusNote);
        else if (i == selected)             drawRaised (g, cell.toFloat(), isQuiet ? shade::face : chosenFace, size::radiusNote);
        else if (i == hovered)              fillRounded (g, flat, color::control, size::radiusNote);

        g.setColour (i == selected ? (isQuiet && isEnabled() ? color::text : color::ink) : ! isEnabled() ? color::textOff : i == hovered ? color::text : color::text2);
        const auto content = cell.withY (0).withHeight (getHeight());       // in line with the controls beside it
        if (o.icon != Icon::none) drawIcon (g, o.icon, (o.label.isEmpty() ? content : content.withWidth (24)).toFloat(), 13.0f);
        if (o.label.isNotEmpty()) drawText (g, o.label, i == selected ? TextStyle::strong : TextStyle::body, content, juce::Justification::centred);
    }
}

void Segmented::mouseDown (const juce::MouseEvent& e)
{
    const int index = optionAt (e.x);
    if (index != selected && isEnabled()) choose (index);
}

void Segmented::choose (int index)
{
    setSelected (index);
    if (onChange) onChange (index);
}

void Segmented::addTo (juce::PopupMenu& menu)
{
    juce::PopupMenu choices;
    for (int i = 0; auto& o : options)
    {
        juce::PopupMenu::Item row (o.name);
        row.setTicked (i == selected).setAction ([safe = juce::Component::SafePointer (this), i] { if (safe != nullptr) safe->choose (i); });
        row.shortcutKeyDescription = o.shortcut;
        choices.addItem (std::move (row));
        ++i;
    }

    menu.addSubMenu (getTitle(), choices, isEnabled());
}

void Segmented::mouseMove (const juce::MouseEvent& e)
{
    if (const int index = optionAt (e.x); isEnabled() && std::exchange (hovered, index) != index) repaint();
}

juce::String Segmented::getTooltip()
{
    if (! isEnabled() && reason.isNotEmpty()) return getTitle() + "\n" + reason;
    if (hovered < 0 || options[(std::size_t) hovered].label.isNotEmpty()) return {};
    const auto& o = options[(std::size_t) hovered];
    return o.name + (o.shortcut.isEmpty() ? "" : "\t" + o.shortcut);
}

Hint Segmented::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (! isEnabled() && reason.isNotEmpty()) return { getTitle() + ": " + reason, {} };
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
    setHasFocusOutline (true);
    setMouseClickGrabsKeyboardFocus (false);
}

const Dropdown::Item* Dropdown::current() const
{
    for (auto& i : items) if (i.id == selected) return &i;
    return nullptr;
}

void Dropdown::setItems (std::vector<Item> i)
{
    if (items == i) return;         // set again with every step of a drag in an editor
    items = std::move (i);
    repaint();
}

void Dropdown::setSelected (int id)                 { if (std::exchange (selected, id) != id) repaint(); }

juce::String Dropdown::shownText() const
{
    const auto* item = current();
    if (item == nullptr) return {};
    auto text = item->text;
    if (textWidth (text, style()) > (float) spaceForText())
        for (auto [word, brief] : { std::pair { "Envelope ", "Env " }, std::pair { "Oscillator ", "Osc " }, std::pair { " oscillator", " osc" }, std::pair { " resonance", " reso" }, std::pair { " modulation", " mod" }, std::pair { " amount", " amt" } })
            text = text.replace (word, brief);
    return text;
}

bool Dropdown::showsAll() const     { return textWidth (shownText(), style()) <= (float) spaceForText(); }

void Dropdown::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    const bool isOver = isMouseOver() && isEnabled();
    if (isOpen)        drawRaised (g, area, shade::onFace, size::radiusControl);
    else if (! isFlat) drawSunk (g, area, size::radiusControl, isOver ? color::wellHover : color::well);
    else if (isOver)   fillRounded (g, area.withTrimmedBottom (1.0f), color::control, size::radiusControl);

    auto content = getLocalBounds().withTrimmedLeft (8).withTrimmedRight (4);
    g.setColour (isOpen ? color::ink : ! isEnabled() ? color::textOff : isOver ? color::text : color::text3);
    drawIcon (g, Icon::chevronDown, content.removeFromRight (12).toFloat(), 12.0f);
    content.removeFromRight (4);

    if (icon != Icon::none)
    {
        g.setColour (isOpen ? color::ink : isEnabled() ? color::text2 : color::textOff);
        drawIcon (g, icon, content.removeFromLeft (14).toFloat(), 13.0f);
        content.removeFromLeft (6);
    }

    g.setColour (! isEnabled() ? color::textOff : isOpen ? color::ink : color::text);
    if (current() != nullptr) drawText (g, shownText(), style(), content);
    else if (textWhenNone.isNotEmpty())
    {
        if (isEnabled() && ! isOpen) g.setColour (color::text3);
        drawText (g, textWhenNone, TextStyle::body, content);
    }
}

void Dropdown::mouseDown (const juce::MouseEvent&)  { if (isEnabled()) open(); }

bool Dropdown::keyPressed (const juce::KeyPress& key)
{
    if (! hasKeyboardFocus (false) || key != juce::KeyPress::returnKey) return false;
    open();
    return true;
}

int Dropdown::idealWidth() const
{
    float text = textWidth (textWhenNone, TextStyle::body);
    for (auto& i : items) text = juce::jmax (text, textWidth (i.text, style()));
    return juce::roundToInt (std::ceil (text)) + widthAround();
}

juce::PopupMenu Dropdown::menu()
{
    juce::PopupMenu result;

    for (auto& i : items)
    {
        if (i.startsGroup) result.addSeparator();
        juce::PopupMenu::Item row (juce::String::repeatedString ("   ", i.depth) + i.text);
        row.itemID = i.id;
        row.setTicked (i.id == selected).setAction ([safe = juce::Component::SafePointer (this), id = i.id] { if (safe != nullptr) safe->choose (id); });

        if (! i.swatch.isTransparent())
        {
            auto swatch = std::make_unique<juce::DrawableRectangle>();
            swatch->setRectangle (juce::Rectangle<float> (3.0f, 3.0f, 8.0f, 8.0f));
            swatch->setFill (i.swatch);
            row.image = std::move (swatch);
        }

        result.addItem (std::move (row));
    }

    if (extendMenu) extendMenu (result);
    return result;
}

void Dropdown::addTo (juce::PopupMenu& to)      { to.addSubMenu (getName() + (current() != nullptr ? ", " + current()->text : juce::String()), menu(), isEnabled()); }

void Dropdown::open()
{
    isOpen = true;
    repaint();

    menu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withItemThatMustBeVisible (selected)
                              .withInitiallySelectedItem (selected).withMinimumWidth (getWidth()).withStandardItemHeight (24),
                          [safe = juce::Component::SafePointer (this)] (int)
    {
        if (safe == nullptr) return;
        safe->isOpen = false;
        safe->repaint();
    });
}

void Dropdown::choose (int id)
{
    if (id == selected) return;
    setSelected (id);
    if (onChange) onChange (id);
}

void Dropdown::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& details)
{
    if (! isEnabled() || items.empty()) return juce::Component::mouseWheelMove (e, details);
    const int by = wheel.next (details);
    if (by == 0) return;

    int index = 0;
    while (index < (int) items.size() && items[(std::size_t) index].id != selected) ++index;
    index = juce::jlimit (0, (int) items.size() - 1, index - by);
    choose (items[(std::size_t) index].id);
}

juce::String Dropdown::getTooltip()
{
    return isEnabled() || reason.isEmpty() ? juce::SettableTooltipClient::getTooltip() : getName() + "\n" + reason;
}

Hint Dropdown::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    if (! isEnabled() && reason.isNotEmpty()) return { getName() + ": " + reason, {} };
    return { getName(), { { "Click", "Choose" }, { "Wheel", "Step" } } };
}
}
