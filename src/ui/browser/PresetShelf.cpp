#include "PresetShelf.h"
#include "commands/PresetSound.h"
#include "devices/Catalog.h"
#include "library/PresetWords.h"

namespace daw::ui
{
namespace
{
juce::String fromUtf8 (std::string_view text)       { return juce::String::fromUTF8 (text.data(), (int) text.size()); }
juce::String shown (std::string_view word)          { return fromUtf8 (presets::shownWord (word)); }
juce::String capitalised (const juce::String& s)    { return s.substring (0, 1).toUpperCase() + s.substring (1); }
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
        for (auto& c : p.characters) words.add (shown (c));
        Entry e { {}, fromUtf8 (p.name), words.isEmpty() ? fromUtf8 (type->name) : words.joinIntoString (", "), commands::playsNotes (p), fromUtf8 (commands::missingSound (p)) };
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
            Kind kind { capitalised (shown (name)), {} };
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
        add ({ std::string (c.name), fromUtf8 (c.title), c.isEffect }, c.kinds, [&] (auto& e) { return presets::categoryOf (e.preset) == c.name; });
}

const PresetShelf::Category* PresetShelf::category (std::string_view id) const
{
    const auto found = std::ranges::find (sorted, id, &Category::id);
    return found != sorted.end() ? &*found : nullptr;
}

std::vector<int> PresetShelf::search (const juce::String& words) const
{
    const auto query = words.toStdString();
    std::vector<std::pair<int, int>> found;             // how well it fits, and which
    for (std::size_t i = 0; i < list.size(); ++i)
        if (const int fit = presets::fit (list[i].preset, query); fit > 0)
            found.emplace_back (list[i].missing.isEmpty() ? fit : 0, (int) i);

    return sortedByFit (std::move (found));
}

std::vector<int> PresetShelf::closest (const juce::String& words) const
{
    const auto query = words.toStdString();
    std::vector<std::pair<int, int>> found;
    int most = 1;

    for (std::size_t i = 0; i < list.size(); ++i)
        if (const int fit = presets::partialFit (list[i].preset, query); list[i].missing.isEmpty() && fit / presets::perFittingWord >= most)
        {
            most = fit / presets::perFittingWord;
            found.emplace_back (fit, (int) i);
        }

    std::erase_if (found, [&] (auto& f) { return f.first / presets::perFittingWord < most; });
    return sortedByFit (std::move (found));
}

int PresetShelf::startFor (std::string_view device, const juce::String& track, const std::function<bool (const Entry&)>& isAllowed) const
{
    std::vector<int> all;
    for (auto& c : sorted) if (c.id != own) for (int i : c.all()) if (list[(std::size_t) i].missing.isEmpty() && isAllowed (list[(std::size_t) i])) all.push_back (i);
    const auto isForDevice = [&] (int i) { return list[(std::size_t) i].preset.device == device; };
    if (std::ranges::any_of (all, isForDevice)) std::erase_if (all, [&] (int i) { return ! isForDevice (i); });

    // A track called Kick wants a kick. Its category says so best, and nothing less counts.
    std::map<std::string, int> counts;
    for (int i : all) ++counts[presets::categoryOf (list[(std::size_t) i].preset)];
    for (auto& word : juce::StringArray::fromTokens (track.toLowerCase(), " _-.0123456789", {}))
        for (int i : all)
            if (word.length() > 2 && presets::fit (list[(std::size_t) i].preset, "category=" + word.toStdString()) > 0) return i;

    const auto most = std::ranges::max_element (counts, {}, [] (auto& c) { return c.second; });
    for (int i : all) if (presets::categoryOf (list[(std::size_t) i].preset) == most->first) return i;
    return -1;
}

std::vector<int> PresetShelf::sortedByFit (std::vector<std::pair<int, int>> found)
{
    std::stable_sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.first > b.first; });
    std::vector<int> result;
    for (auto& f : found) result.push_back (f.second);
    return result;
}

int PresetShelf::find (std::string_view device, std::string_view name) const
{
    // An instrument can stand behind the note effects of its preset.
    int found = -1;
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const auto& p = list[i].preset;
        if (p.name != name) continue;
        if (p.device == device) return (int) i;
        if (std::ranges::count (p.following, device, &presets::Preset::Device::type) > 0) found = (int) i;
    }
    return found;
}

int PresetShelf::beside (int index, int step, const std::function<bool (const Entry&)>& isAllowed) const
{
    const auto* home = category (presets::categoryOf (list[(std::size_t) index].preset));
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
