#include "ShortcutsPanel.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr int rowHeight = 24, headingHeight = 30, areaGap = 14, columnGap = 32, capHeight = 18, capPadding = 6;

int heightOf (const ShortcutsPanel::Area& area)     { return headingHeight + (int) area.actions.size() * rowHeight + areaGap; }

juce::String nameOf (const ActionInfo& a)           { return juce::String (a.name).trimCharactersAtEnd ("."); }

/** From right to left, so that all keys end in a line. Returns what is left of the area. */
juce::Rectangle<int> drawKeys (juce::Graphics& g, const ActionInfo& action, juce::Rectangle<int> area)
{
    for (auto key = action.keys.rbegin(); key != action.keys.rend(); ++key)
    {
        if (key != action.keys.rbegin())
        {
            g.setColour (color::text3);
            drawText (g, "or", TextStyle::small, area.removeFromRight (24), juce::Justification::centred);
        }

        const auto words = keyWords (*key);
        for (int i = words.size(); --i >= 0;)
        {
            const int width = juce::jmax (capHeight, juce::roundToInt (textWidth (words[i], TextStyle::small)) + 2 * capPadding);
            const auto cap = area.removeFromRight (width).withSizeKeepingCentre (width, capHeight);
            drawRaised (g, cap.toFloat(), shade::face, size::radiusItem);
            g.setColour (color::text);
            drawText (g, words[i], TextStyle::small, cap, juce::Justification::centred);
            if (i > 0) area.removeFromRight (3);
        }
    }

    return area;
}
}

ShortcutsPanel::ShortcutsPanel()
{
    search.onTextChange = [this] { update(); };
    search.setEscapeAndReturnKeysConsumed (false);      // Escape closes the window
    search.addKeyListener (this);
    setWantsKeyboardFocus (true);
    view.setViewedComponent (&list, false);
    view.setScrollBarsShown (true, false);
    list.setTitle ("Shortcuts");
    addAndMakeVisible (search);
    addAndMakeVisible (view);
    setSize (idealWidth, idealHeight);
    update();
}

std::vector<ShortcutsPanel::Area> ShortcutsPanel::find (const juce::String& text)
{
    const auto wordsOf = [] (const juce::String& t) { auto words = juce::StringArray::fromTokens (t, " ", {}); words.removeEmptyStrings(); return words; };
    const auto wanted = wordsOf (text.trim() == "+" ? text : text.replace ("+", " "));      // "Ctrl+D" is "Ctrl D", but a plus of its own is a key
    std::vector<Area> areas;

    for (auto& action : allActions())
    {
        if (action.keys.empty()) continue;
        const juce::String area = areaOf (action);
        auto words = wordsOf (nameOf (action) + " " + area);
        for (auto& key : action.keys) words.addArray (keyWords (key));
        if (! std::ranges::all_of (wanted, [&] (auto& w) { return std::ranges::any_of (words, [&] (auto& word) { return word.startsWithIgnoreCase (w); }); })) continue;

        auto at = std::ranges::find (areas, area, &Area::name);
        if (at == areas.end()) at = areas.insert (at, { area, {} });
        at->actions.push_back (&action);
    }

    return areas;
}

void ShortcutsPanel::update()
{
    list.areas = find (search.getText());
    view.setViewPosition (0, 0);
    resized();
    repaint();
}

/** The caret of a single line has no use for these. */
bool ShortcutsPanel::keyPressed (const juce::KeyPress& key, juce::Component*)
{
    using K = juce::KeyPress;
    return (key == K::upKey || key == K::downKey || key == K::pageUpKey || key == K::pageDownKey) && view.keyPressed (key);
}

void ShortcutsPanel::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    g.setColour (color::text3);
    drawText (g, "What the mouse can do with a thing, and with which keys, is at the bottom of the main window while the pointer is over it.", TextStyle::small,
              getLocalBounds().reduced (size::inset, 0).removeFromBottom (size::toolbar));
    if (list.areas.empty()) drawText (g, "No shortcut has these words", TextStyle::body, view.getBounds().removeFromTop (headingHeight));
}

void ShortcutsPanel::resized()
{
    auto area = getLocalBounds().reduced (size::inset);
    search.setBounds (area.removeFromTop (size::controlHeight));
    area.removeFromTop (size::inset);
    view.setBounds (area.withTrimmedBottom (size::toolbar - size::inset));
    list.setSize (view.getWidth() - view.getScrollBarThickness() - size::gap, list.idealHeight());
}

//==============================================================================
int ShortcutsPanel::List::columnBreak() const
{
    int all = 0, first = 0, count = 0;
    for (auto& area : areas) all += heightOf (area);

    // An area goes where the taller column ends up shorter.
    for (; count < (int) areas.size(); ++count)
    {
        const int height = heightOf (areas[(std::size_t) count]);
        if (count > 0 && std::max (first + height, all - first - height) > std::max (first, all - first)) break;
        first += height;
    }

    return count;
}

int ShortcutsPanel::List::idealHeight() const
{
    int columns[2] {};
    for (int i = 0; i < (int) areas.size(); ++i) columns[i >= columnBreak()] += heightOf (areas[(std::size_t) i]);
    return std::max (columns[0], columns[1]);
}

void ShortcutsPanel::List::paint (juce::Graphics& g)
{
    const int width = (getWidth() - columnGap) / 2, next = columnBreak();
    auto column = getLocalBounds().withWidth (width);

    for (int i = 0; i < (int) areas.size(); ++i)
    {
        if (i == next) column = getLocalBounds().withLeft (getWidth() - width);
        const auto heading = column.removeFromTop (headingHeight);
        g.setColour (color::text);
        drawText (g, areas[(std::size_t) i].name, TextStyle::strong, heading);
        drawGroove (g, heading, 0, 0);

        for (auto* action : areas[(std::size_t) i].actions)
        {
            const auto row = column.removeFromTop (rowHeight);
            const auto left = drawKeys (g, *action, row);
            g.setColour (color::text2);
            drawText (g, nameOf (*action), TextStyle::body, left.withTrimmedRight (size::gap));
        }

        column.removeFromTop (areaGap);
    }
}
}
