#include "LoadGuard.h"
#include <map>

namespace daw::plugins
{
namespace
{
/** Programs that run at the same time each have a number of their own in the names of their notes, and a lock on
    it. The system lets go of the lock however a program ends, which tells a note that was left behind. */
constexpr int numNumbers = 16;

struct Number
{
    int number = 0;
    std::unique_ptr<juce::InterProcessLock> lock;
};

std::unique_ptr<juce::InterProcessLock> tryLock (const juce::File& folder, int number)
{
    auto lock = std::make_unique<juce::InterProcessLock> ("SpritzDAW-" + juce::String::toHexString (folder.getFullPathName().hashCode64()) + "-" + juce::String (number));
    return lock->enter (0) ? std::move (lock) : nullptr;
}

/** The numbers of this program, one for each folder of settings. They are kept until it ends. */
std::map<juce::String, Number>& ownNumbers()
{
    static std::map<juce::String, Number> numbers;
    return numbers;
}

const Number* ownNumber (const juce::File& folder)
{
    auto& own = ownNumbers()[folder.getFullPathName()];
    for (int i = 0; own.lock == nullptr && i < numNumbers; ++i) own = { i, tryLock (folder, i) };
    return own.lock != nullptr ? &own : nullptr;
}
}

juce::File LoadGuard::folderOf (te::Engine& engine)     { return engine.getPropertyStorage().getPropertiesFile().getFile().getSiblingFile ("Loading"); }

LoadGuard::LoadGuard (te::Engine& engine, const juce::PluginDescription& d)
{
    const auto folder = folderOf (engine);
    const auto* own = ownNumber (folder);
    if (own == nullptr || ! folder.createDirectory()) return;

    // Never the name of a note that somebody else has left under this number.
    note = folder.getChildFile (juce::String (own->number) + "-" + juce::Uuid().toString() + ".xml");
    juce::FileOutputStream out (note);
    if (out.openedOk()) d.createXml()->writeTo (out);
}

LoadGuard::~LoadGuard()                         { note.deleteFile(); }

std::vector<juce::PluginDescription> LoadGuard::takeCulprits (te::Engine& engine)
{
    const auto folder = folderOf (engine);
    std::vector<juce::PluginDescription> found;

    for (int number = 0; number < numNumbers; ++number)
    {
        const auto notes = folder.findChildFiles (juce::File::findFiles, false, juce::String (number) + "-*.xml");
        if (notes.isEmpty()) continue;

        // This program could lock its own number again, and would let go of it afterward.
        const auto own = ownNumbers().find (folder.getFullPathName());
        if (own != ownNumbers().end() && own->second.lock != nullptr && own->second.number == number) continue;
        const auto lock = tryLock (folder, number);
        if (lock == nullptr) continue;

        for (auto& file : notes)
        {
            if (const auto xml = juce::parseXML (file))
                if (juce::PluginDescription d; d.loadFromXml (*xml)) found.push_back (d);
            file.deleteFile();
        }
    }

    return found;
}
}
