#pragma once

#include <juce_core/juce_core.h>
#include <string>
#include <vector>

namespace daw::library
{
/** The sounds that the user marked as favorites, and those used last. A sound of the catalog is known by its id,
    and one of the user's own files by its path. They belong to the user, not to a project. Message thread only. */
class KeptSounds
{
public:
    static constexpr std::size_t mostRecent = 20;

    struct Listener
    {
        virtual ~Listener() = default;
        virtual void keptSoundsChanged() = 0;
    };

    KeptSounds() = default;
    ~KeptSounds();

    /** Those of whoever uses this program, for commands. Null where no program keeps any, as in a test. */
    static KeptSounds* ofUser();
    void setOfUser();                                       // for as long as this lives

    void addListener (Listener* l)                          { listeners.add (l); }
    void removeListener (Listener* l)                       { listeners.remove (l); }

    const std::vector<std::string>& favorites() const       { return marked; }      // in the order they were marked
    const std::vector<std::string>& recent() const          { return used; }        // the last one first
    bool isFavorite (const std::string& id) const;
    void setFavorite (const std::string& id, bool);
    void noteUse (const std::string& id);

    /** One line of text for the settings. What can't be read is left out. */
    juce::String toText() const;
    void read (const juce::String&);

private:
    std::vector<std::string> marked, used;
    juce::ListenerList<Listener> listeners;

    void changed();
    JUCE_DECLARE_NON_COPYABLE (KeptSounds)
};
}
