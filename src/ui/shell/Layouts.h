#pragma once

#include "ui/shell/layout/Layout.h"

namespace daw::ui
{
/** The layouts that the program keeps, whatever project is open: how the views are now, and those
    that the user saved under a name. */
class Layouts
{
public:
    static constexpr const char* standard = "Standard";

    /** Those that come with the program, in the order of the menu. */
    static const juce::StringArray& builtIn();

    /** How the views are now. Nothing before anyone has seen or changed them; the usual layout then still follows the size of the window. */
    const std::optional<layout::Layout>& current() const    { return now; }
    void setCurrent (const layout::Layout&);

    /** The names of the user's own. */
    juce::StringArray own() const;
    void save (const juce::String& name, const layout::Layout&);
    void remove (const juce::String& name);

    /** What a name stands for, worked out for an area if it came with the program. */
    std::optional<layout::Layout> find (const juce::String& name, juce::Rectangle<int> area) const;

    /** The one that Reset goes back to. */
    const juce::String& chosen() const                      { return chosenName; }
    void setChosen (const juce::String& name);

    /** Everything as text for the settings. What can't be read is left out. */
    juce::String toText() const;
    void read (const juce::String&);

    std::function<void()> onChange;

private:
    std::optional<layout::Layout> now;
    std::vector<std::pair<juce::String, layout::Layout>> named;
    juce::String chosenName { standard };

    void changed()                                          { if (onChange) onChange(); }
};
}
