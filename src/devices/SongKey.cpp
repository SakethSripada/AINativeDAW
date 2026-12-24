#include "SongKey.h"
#include "model/Ids.h"
#include "model/MusicalKey.h"

namespace daw::devices
{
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
    const auto key = MusicalKey::parse (state.getChildWithName (ids::project)[ids::key].toString());
    packed = key ? (std::uint32_t) key->root << 16 | key->scale().notes : 0;
}

void SongKey::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    if (property == ids::key && tree.hasType (ids::project)) read();
}

void setKey (dsp::Transport& transport, const tracktion::engine::Edit& edit)
{
    if (const auto key = MusicalKey::parse (edit.state.getChildWithName (ids::project)[ids::key].toString()))
    {
        transport.keyRoot = key->root;
        transport.keyNotes = key->scale().notes;
    }
}
}
