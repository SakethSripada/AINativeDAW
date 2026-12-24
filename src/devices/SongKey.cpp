#include "SongKey.h"
#include "model/Ids.h"
#include "model/MusicalKey.h"

namespace daw::devices
{
namespace
{
const juce::Identifier keyId { "key" };

std::uint16_t notesOf (const MusicalKey& key)
{
    int notes = 0;
    for (int n = 0; n < 12; ++n) if (key.contains (key.root + n)) notes |= 1 << n;
    return (std::uint16_t) notes;
}
}

SongKey::SongKey (tracktion::engine::Edit& edit) : state (edit.state)
{
    state.addListener (this);
    read();
}

void SongKey::writeTo (dsp::Transport& transport) const
{
    const auto both = packed.load (std::memory_order_relaxed);
    transport.keyRoot = (int) (both >> 16);
    transport.keyNotes = (std::uint16_t) (both & 0xffff);
}

void SongKey::read()
{
    const auto key = MusicalKey::parse (state.getChildWithName (ids::project)[keyId].toString());
    packed = key ? (std::uint32_t) key->root << 16 | notesOf (*key) : 0;
}

void SongKey::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    if (property == keyId && tree.hasType (ids::project)) read();
}

void setKey (dsp::Transport& transport, const tracktion::engine::Edit& edit)
{
    if (const auto key = MusicalKey::parse (edit.state.getChildWithName (ids::project)[keyId].toString()))
    {
        transport.keyRoot = key->root;
        transport.keyNotes = notesOf (*key);
    }
}
}
