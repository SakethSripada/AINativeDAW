#include "KeptSounds.h"
#include "library/Catalog.h"

namespace daw::library
{
namespace
{
KeptSounds* theUsers = nullptr;
}

KeptSounds::~KeptSounds()                       { if (theUsers == this) theUsers = nullptr; }
KeptSounds* KeptSounds::ofUser()                { return theUsers; }
void KeptSounds::setOfUser()                    { theUsers = this; }

bool KeptSounds::isFavorite (const std::string& id) const       { return std::ranges::find (marked, id) != marked.end(); }

void KeptSounds::setFavorite (const std::string& id, bool shouldBe)
{
    if (id.empty() || isFavorite (id) == shouldBe) return;
    if (shouldBe) marked.push_back (id); else std::erase (marked, id);
    changed();
}

void KeptSounds::noteUse (const std::string& id)
{
    if (id.empty() || (! used.empty() && used.front() == id)) return;
    std::erase (used, id);
    used.insert (used.begin(), id);
    if (used.size() > mostRecent) used.resize (mostRecent);
    changed();
}

void KeptSounds::changed()
{
    Catalog::get().setFavorites (marked);
    listeners.call ([] (Listener& l) { l.keptSoundsChanged(); });
}

juce::String KeptSounds::toText() const
{
    const auto listOf = [] (const std::vector<std::string>& ids)
    {
        juce::Array<juce::var> list;
        for (auto& id : ids) list.add (juce::String::fromUTF8 (id.c_str()));
        return juce::var (list);
    };

    auto saved = std::make_unique<juce::DynamicObject>();
    saved->setProperty ("favorites", listOf (marked));
    saved->setProperty ("recent", listOf (used));
    return juce::JSON::toString (juce::var (saved.release()), true);
}

void KeptSounds::read (const juce::String& text)
{
    const auto saved = juce::JSON::parse (text);
    const auto idsOf = [&] (const char* name)
    {
        std::vector<std::string> ids;
        if (const auto* list = saved[name].getArray())
            for (auto& id : *list) if (id.isString() && id.toString().isNotEmpty()) ids.push_back (id.toString().toStdString());
        return ids;
    };

    marked = idsOf ("favorites");
    used = idsOf ("recent");
    if (used.size() > mostRecent) used.resize (mostRecent);
    changed();
}
}
