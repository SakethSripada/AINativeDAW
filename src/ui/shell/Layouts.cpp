#include "Layouts.h"

namespace daw::ui
{
namespace
{
constexpr const char* chosenLine = "chosen ";       // these start a line; a layout's own lines follow the other two
constexpr const char* nowLine = "now";
constexpr const char* ownLine = "own ";
}

const juce::StringArray& Layouts::builtIn()
{
    static const juce::StringArray names { standard, "Writing", "Mixing", "Sound design" };
    return names;
}

void Layouts::setCurrent (const layout::Layout& l)
{
    if (now == l) return;
    now = l;
    changed();
}

juce::StringArray Layouts::own() const
{
    juce::StringArray names;
    for (auto& entry : named) names.add (entry.first);
    return names;
}

void Layouts::save (const juce::String& name, const layout::Layout& l)
{
    const auto place = std::find_if (named.begin(), named.end(), [&] (auto& n) { return n.first == name; });
    if (place != named.end()) place->second = l;
    else named.emplace_back (name, l);
    changed();
}

void Layouts::remove (const juce::String& name)
{
    std::erase_if (named, [&] (auto& n) { return n.first == name; });
    if (chosenName == name) chosenName = standard;
    changed();
}

std::optional<layout::Layout> Layouts::find (const juce::String& name, juce::Rectangle<int> area) const
{
    for (auto& [n, l] : named) if (n == name) return l;

    using layout::Layout;
    switch (builtIn().indexOf (name))
    {
        case 0:     return Layout::usual (area);
        case 1:     return Layout::writing (area);
        case 2:     return Layout::mixing (area);
        case 3:     return Layout::soundDesign (area);
        default:    return {};
    }
}

void Layouts::setChosen (const juce::String& name)
{
    chosenName = name;
    changed();
}

//==============================================================================
juce::String Layouts::toText() const
{
    juce::String text;
    text << chosenLine << chosenName << "\n";
    if (now) text << nowLine << "\n" << juce::String (now->toText()) << "\n";
    for (auto& [name, l] : named) text << ownLine << name << "\n" << juce::String (l.toText()) << "\n";
    return text;
}

void Layouts::read (const juce::String& text)
{
    const auto lines = juce::StringArray::fromLines (text);
    const auto isHeading = [] (const juce::String& line) { return line == nowLine || line.startsWith (ownLine) || line.startsWith (chosenLine); };

    for (int i = 0; i < lines.size(); ++i)
    {
        const auto& heading = lines[i];
        if (heading.startsWith (chosenLine)) chosenName = heading.fromFirstOccurrenceOf (chosenLine, false, false);
        if (heading != nowLine && ! heading.startsWith (ownLine)) continue;

        juce::StringArray body;
        while (i + 1 < lines.size() && ! isHeading (lines[i + 1])) body.add (lines[++i]);
        body.removeEmptyStrings();
        const auto l = layout::Layout::parse (body.joinIntoString ("\n").toStdString());
        if (! l) continue;
        if (heading == nowLine) now = l;
        else named.emplace_back (heading.fromFirstOccurrenceOf (ownLine, false, false), *l);
    }

    if (! builtIn().contains (chosenName) && ! own().contains (chosenName)) chosenName = standard;
}
}
