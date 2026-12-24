#include "LibraryItem.h"
#include "model/MidiFiles.h"

namespace daw::ui
{
namespace
{
/** A sound of one hit rings no longer than this. */
constexpr double longestHit = 2.0;

bool isDrumType (const std::string& type)
{
    for (auto* t : { "kick", "snare", "clap", "hat", "open hat", "rim", "tom", "cymbal", "perc" }) if (type == t) return true;
    return false;
}
}

LibraryItem::Role LibraryItem::role() const
{
    using Type = library::SoundEntry::Type;
    if (kind == Kind::midi) return Role::notes;

    if (kind == Kind::audio)
    {
        if (facts.isLoop || facts.tempo) return Role::loop;
        const double length = part.isEmpty() ? seconds : part.getLength();
        return length > 0 ? (length <= longestHit ? Role::drum : Role::loop) : isDrumType (facts.type) ? Role::drum : Role::loop;
    }

    if (entry.kind == library::effectKind) return Role::effect;
    return entry.type == Type::kit ? Role::kit : entry.type == Type::drum ? Role::drum : Role::instrument;
}

LibraryItem LibraryItem::of (library::SoundEntry e)
{
    LibraryItem item;
    item.kind = Kind::catalog;
    item.name = juce::String::fromUTF8 (e.name.c_str());
    item.entry = std::move (e);
    return item;
}

LibraryItem LibraryItem::of (const library::Sound& s)
{
    LibraryItem item;
    item.name = s.name;
    item.file = s.file();
    item.facts = s.facts;
    item.seconds = s.seconds;
    return item;
}

LibraryItem LibraryItem::of (const juce::File& file)
{
    LibraryItem item;
    item.file = file;
    item.name = file.getFileNameWithoutExtension();
    if (midifiles::isMidiFile (file)) item.kind = Kind::midi;
    else item.facts = library::factsFrom (file.getParentDirectory().getFileName() + "/" + item.name);
    return item;
}
}
