#include "Presets.h"
#include "FactoryPresets.h"
#include "devices/Catalog.h"

namespace daw::presets
{
namespace
{
juce::String toJuce (std::string_view text)     { return juce::String::fromUTF8 (text.data(), (int) text.size()); }

std::vector<Preset> readFactoryPresets()
{
    std::vector<Preset> presets;

    for (int i = 0; i < FactoryPresets::namedResourceListSize; ++i)
    {
        int size = 0;
        const auto* data = FactoryPresets::getNamedResource (FactoryPresets::namedResourceList[i], size);
        const auto name = juce::String::fromUTF8 (FactoryPresets::originalFilenames[i]).upToLastOccurrenceOf (extension, false, false);
        auto preset = parse (name.toStdString(), juce::String::fromUTF8 (data, size));
        jassert (preset);
        preset->isFactory = true;
        presets.push_back (std::move (*preset));
    }

    return presets;
}

void sort (std::vector<Preset>& presets)
{
    std::stable_sort (presets.begin(), presets.end(), [] (auto& a, auto& b) { return toJuce (a.name).compareNatural (toJuce (b.name)) < 0; });
}

struct Store
{
    std::vector<Preset> factory = readFactoryPresets(), user;
    juce::File folder;
    int reading = 0;                                    // counts folders, so that a late answer for an old one is dropped

    static Store& get()                                 { static Store store; return store; }
};

/** Reads folders on a thread that ends before JUCE does. A detached one could still be starting
    when the program quits, and would then use what is already gone. */
struct Reader final : private juce::DeletedAtShutdown
{
    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName ("Presets").withNumberOfThreads (1) };

    ~Reader() override                                  { clearSingletonInstance(); }
    JUCE_DECLARE_SINGLETON_INLINE (Reader, false)
};

std::vector<Preset>::iterator findUserPreset (const Preset& p)
{
    auto& user = Store::get().user;
    return std::find_if (user.begin(), user.end(), [&] (auto& u) { return u.device == p.device && toJuce (u.name).equalsIgnoreCase (toJuce (p.name)); });
}
}

std::string Preset::toString() const
{
    auto text = "device = " + device + "\n";
    if (! tags.empty()) text += "tags = " + tags + "\n";
    text += "\n";
    for (auto& [setting, value] : settings) text += setting + " = " + value + "\n";
    return text;
}

Result<Preset> parse (std::string name, const juce::String& text)
{
    Preset preset;
    preset.name = std::move (name);

    for (const auto& line : juce::StringArray::fromLines (text))
    {
        if (line.trim().isEmpty() || line.trimStart().startsWithChar ('#')) continue;
        const auto key = line.upToFirstOccurrenceOf ("=", false, false).trim().toStdString();
        const auto value = line.fromFirstOccurrenceOf ("=", false, false).trim().toStdString();
        if (key.empty() || value.empty()) return Error { "'" + line.toStdString() + "' is not a setting" };

        if (key == "device")    preset.device = value;
        else if (key == "tags") preset.tags = value;
        else                    preset.settings.emplace_back (key, value);
    }

    if (devices::findType (preset.device) == nullptr) return Error { "it is for a device that this version doesn't have" };
    return preset;
}

std::vector<Preset> readFolder (const juce::File& folder)
{
    constexpr juce::int64 largest = 64 * 1024;          // anything bigger isn't a preset
    std::vector<Preset> presets;

    for (const auto& entry : juce::RangedDirectoryIterator (folder, true, juce::String ("*") + extension))
        if (const auto file = entry.getFile(); entry.getFileSize() <= largest)
            if (auto preset = parse (file.getFileNameWithoutExtension().toStdString(), file.loadFileAsString()))
                presets.push_back (std::move (*preset));

    return presets;
}

std::vector<Preset> all()
{
    auto presets = Store::get().user;
    presets.insert (presets.end(), Store::get().factory.begin(), Store::get().factory.end());
    return presets;
}

std::vector<Preset> search (std::string_view words)
{
    const auto wanted = juce::StringArray::fromTokens (toJuce (words), false);
    auto presets = all();

    std::erase_if (presets, [&] (const Preset& p)
    {
        const auto text = toJuce (p.name + " " + p.device + " " + std::string (devices::findType (p.device)->name) + " " + p.tags);
        return std::any_of (wanted.begin(), wanted.end(), [&] (auto& word) { return ! text.containsIgnoreCase (word); });
    });

    return presets;
}

Result<Preset> find (std::string_view name, std::string_view device)
{
    std::vector<Preset> matches;

    for (auto& p : all())
    {
        if (p.device != device) continue;
        if (toJuce (p.name).equalsIgnoreCase (toJuce (name))) return p;
        if (toJuce (p.name).containsIgnoreCase (toJuce (name))) matches.push_back (p);
    }

    const auto quoted = "'" + std::string (name) + "'";

    if (matches.size() == 1) return matches.front();
    if (matches.empty())     return Error { std::string (device) + " has no preset called " + quoted + "; read(\"presets('" + std::string (device) + "')\") lists them" };

    std::string list;
    for (std::size_t i = 0; i < std::min<std::size_t> (matches.size(), 5); ++i) list += (i == 0 ? "" : ", ") + matches[i].name;
    return Error { quoted + " could be " + list };
}

void setUserFolder (const juce::File& folder, std::function<void()> onRead)
{
    auto& store = Store::get();
    store.folder = folder;
    store.user.clear();

    Reader::getInstance()->pool.addJob ([folder, onRead = std::move (onRead), reading = ++store.reading]
    {
        auto found = readFolder (folder);
        sort (found);

        juce::MessageManager::callAsync ([found = std::move (found), onRead, reading]
        {
            auto& current = Store::get();
            if (current.reading != reading) return;

            // One that was saved in the meantime is newer than what was read.
            for (auto& p : found) if (findUserPreset (p) == current.user.end()) current.user.push_back (p);
            sort (current.user);
            if (onRead) onRead();
        });
    });
}

juce::File userFolder()     { return Store::get().folder; }

Status checkCanSave (const Preset& p, bool mayReplace)
{
    const auto name = toJuce (p.name);
    const auto quoted = "'" + p.name + "'";
    if (name.isEmpty() || name.length() > 60 || name != name.trim() || name.startsWithChar ('.') || juce::File::createLegalFileName (name) != name)
        return Error { quoted + " can't be the name of a file; use up to 60 letters, digits and spaces" };

    auto& store = Store::get();
    if (store.folder == juce::File()) return Error { "there is no folder for presets" };

    if (std::any_of (store.factory.begin(), store.factory.end(), [&] (auto& f) { return f.device == p.device && toJuce (f.name).equalsIgnoreCase (name); }))
        return Error { quoted + " comes with the application; choose another name" };

    if (! mayReplace && findUserPreset (p) != store.user.end())
        return Error { "the user already has a preset called " + quoted + "; choose another name" };

    return Ok {};
}

Status save (const Preset& p, bool mayReplace)
{
    if (auto status = checkCanSave (p, mayReplace); ! status) return status;

    auto& store = Store::get();
    const auto file = store.folder.getChildFile (toJuce (p.device)).getChildFile (toJuce (p.name) + extension);
    if (! file.getParentDirectory().createDirectory() || ! file.replaceWithText (toJuce (p.toString()), false, false, "\n"))
        return Error { "the preset could not be written to " + file.getFullPathName().toStdString() };

    if (const auto old = findUserPreset (p); old != store.user.end()) *old = p;
    else                                                              store.user.push_back (p);

    sort (store.user);
    return Ok {};
}
}
