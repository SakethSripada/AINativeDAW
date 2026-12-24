#pragma once

#include "ui/devices/faces/DeviceFace.h"
#include <map>

namespace daw::ui
{
/** Which page and size the window of each kind of device had last, for every project. The application keeps the
    text between sessions. For the message thread only. */
class WindowMemory
{
public:
    struct Last { Page page = Page::simple; double zoom = 1.0; };

    static constexpr double sizes[] { 0.75, 1.0, 1.25, 1.5, 2.0 };

    static WindowMemory& get()                          { static WindowMemory memory; return memory; }

    Last of (const std::string& device) const           { const auto found = known.find (device); return found != known.end() ? found->second : Last(); }
    void set (const std::string& device, const Last& l) { known[device] = l; if (onChanged) onChanged (toText()); }

    std::function<void (const juce::String&)> onChanged;

    juce::String toText() const                         // "compressor full 1.25; eq simple 1"
    {
        juce::StringArray all;
        for (auto& [device, last] : known) all.add (juce::String (device) + (last.page == Page::full ? " full " : " simple ") + juce::String (last.zoom));
        return all.joinIntoString ("; ");
    }

    void fromText (const juce::String& text)
    {
        known.clear();
        for (auto& entry : juce::StringArray::fromTokens (text, ";", {}))
            if (const auto words = juce::StringArray::fromTokens (entry.trim(), " ", {}); words.size() == 3)
                known[words[0].toStdString()] = { words[1] == "full" ? Page::full : Page::simple, juce::jlimit (sizes[0], 2.0, words[2].getDoubleValue()) };
    }

private:
    std::map<std::string, Last> known;
};
}
