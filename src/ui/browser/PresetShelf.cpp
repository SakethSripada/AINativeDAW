#include "PresetShelf.h"
#include "commands/PresetSound.h"
#include "devices/Catalog.h"
#include "library/PresetWords.h"

namespace daw::ui
{
namespace
{
juce::String fromUtf8 (std::string_view text)       { return juce::String::fromUTF8 (text.data(), (int) text.size()); }
juce::String capitalised (const juce::String& s)    { return s == "fm" ? juce::String ("FM") : s.substring (0, 1).toUpperCase() + s.substring (1); }

/** The words of the files are for one sound; these are for a list of them. */
juce::String titleOf (std::string_view id)
{
    static const std::map<std::string_view, const char*> titles
    {
        { "bass", "Basses" }, { "lead", "Leads" }, { "pluck", "Plucks" }, { "bell", "Bells" }, { "pad", "Pads" }, { "vocal", "Voices" },
        { "texture", "Textures" }, { "fx", "Risers and hits" }, { "drum", "Drums" }, { "mix", "Whole chains" }, { "echo", "Echoes" }, { "notes", "Note effects" }
    };
    const auto found = titles.find (id);
    return found != titles.end() ? juce::String (found->second) : capitalised (fromUtf8 (id));
}

bool makesSound (const presets::Preset& p)
{
    // Asking needs a device, and they aren't cheap to make.
    static std::map<std::string, bool, std::less<>> known;
    const auto isInstrument = [] (const std::string& id)
    {
        const auto [place, isNew] = known.try_emplace (id, false);
        if (const auto* type = isNew ? devices::findType (id) : nullptr) place->second = type->create()->isInstrument();
        return place->second;
    };

    return isInstrument (p.device) || std::ranges::any_of (p.following, [&] (auto& d) { return isInstrument (d.type); });
}
}

std::vector<int> PresetShelf::Category::all() const
{
    std::vector<int> result;
    for (auto& k : kinds) result.insert (result.end(), k.entries.begin(), k.entries.end());
    return result;
}

PresetShelf::PresetShelf()
{
    for (auto& p : presets::all())
    {
        const auto* type = devices::findType (p.device);
        if (type == nullptr) continue;
        juce::StringArray words;
        for (auto& c : p.characters) words.add (fromUtf8 (c));
        Entry e { {}, fromUtf8 (p.name), words.isEmpty() ? fromUtf8 (type->name) : words.joinIntoString (", "), makesSound (p), fromUtf8 (commands::missingSound (p)) };
        e.preset = std::move (p);
        list.push_back (std::move (e));
    }

    // Those that can't be used are at the end of their kind.
    std::stable_partition (list.begin(), list.end(), [] (auto& e) { return e.missing.isEmpty(); });

    const auto add = [this] (Category c, const std::vector<std::string_view>& kinds, const auto& belongs)
    {
        std::vector<std::string_view> names (kinds);
        names.push_back ({});                           // for those with none, or one that isn't known
        std::vector<bool> isTaken (list.size());

        for (auto name : names)
        {
            Kind kind { capitalised (fromUtf8 (name)), {} };
            for (std::size_t i = 0; i < list.size(); ++i)
                if (! isTaken[i] && belongs (list[i]) && (name.empty() || presets::kindOf (list[i].preset) == name))
                {
                    isTaken[i] = true;
                    kind.entries.push_back ((int) i);
                }

            c.count += (int) kind.entries.size();
            if (! kind.entries.empty()) c.kinds.push_back (std::move (kind));
        }

        if (c.count > 0) sorted.push_back (std::move (c));
    };

    add ({ own, "Yours" }, {}, [] (auto& e) { return ! e.preset.isFactory; });
    for (auto& c : presets::categories())
        add ({ std::string (c.name), titleOf (c.name), c.isEffect }, c.kinds, [&] (auto& e) { return presets::categoryOf (e.preset) == c.name; });
}

const PresetShelf::Category* PresetShelf::category (std::string_view id) const
{
    const auto found = std::ranges::find (sorted, id, &Category::id);
    return found != sorted.end() ? &*found : nullptr;
}

std::vector<int> PresetShelf::search (const juce::String& words) const
{
    std::vector<std::pair<int, int>> found;             // how well it fits, and which
    for (std::size_t i = 0; i < list.size(); ++i)
        if (const int fit = presets::fit (list[i].preset, words.toStdString()); fit > 0)
            found.emplace_back (list[i].missing.isEmpty() ? fit : 0, (int) i);

    std::stable_sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.first > b.first; });
    std::vector<int> result;
    for (auto& f : found) result.push_back (f.second);
    return result;
}

int PresetShelf::find (std::string_view device, std::string_view name) const
{
    const auto found = std::ranges::find_if (list, [&] (auto& e) { return e.preset.device == device && e.preset.name == name; });
    return found != list.end() ? (int) (found - list.begin()) : -1;
}

int PresetShelf::beside (int index, int step, const std::function<bool (const Entry&)>& isAllowed) const
{
    // Before anything was loaded it starts with the first there is.
    const auto* home = index >= 0 ? category (presets::categoryOf (list[(std::size_t) index].preset)) : nullptr;
    std::vector<int> order;
    if (home != nullptr) order = home->all();
    else for (auto& c : sorted) if (c.id != own) for (int i : c.all()) order.push_back (i);

    std::erase_if (order, [&] (int i) { return i != index && ! (list[(std::size_t) i].missing.isEmpty() && isAllowed (list[(std::size_t) i])); });
    if (order.empty()) return -1;
    const auto place = std::ranges::find (order, index);
    if (place == order.end()) return step > 0 ? order.front() : order.back();
    const int count = (int) order.size(), next = order[(std::size_t) (((int) (place - order.begin()) + step + count) % count)];
    return next != index ? next : -1;
}
}
