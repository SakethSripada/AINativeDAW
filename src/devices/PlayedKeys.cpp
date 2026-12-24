#include "PlayedKeys.h"
#include <algorithm>
#include <cmath>

namespace daw::devices
{
namespace
{
std::uint8_t keyOf (const dsp::NoteEvent& e)            { return (std::uint8_t) std::clamp (std::lround (e.pitch), 0L, (long) PlayedKeys::numKeys - 1); }
}

void PlayedKeys::take (std::span<const dsp::NoteEvent> events)
{
    using Type = dsp::NoteEvent::Type;

    for (auto& e : events)
    {
        if (e.type == Type::allOff) releaseAll();
        else if (e.type == Type::on)
        {
            const auto key = keyOf (e);
            auto& word = words[key];
            const auto strikes = (word.load (std::memory_order_relaxed) >> 8) + 1, velocity = (std::uint32_t) std::lround (std::clamp (e.velocity, 0.0f, 1.0f) * 127.0f);
            const bool hasRoom = numHeld < held.size();
            if (hasRoom) held[numHeld++] = { e.noteId, key };
            word.store ((strikes << 8) | (velocity << 1) | (hasRoom ? 1u : 0u), std::memory_order_relaxed);
        }
        else if (auto* note = e.type == Type::off || e.type == Type::slide ? find (e.noteId) : nullptr)
        {
            const auto before = note->key;
            if (e.type == Type::slide) note->key = keyOf (e);
            else                       *note = held[--numHeld];
            setHeld (before, isAnyOn (before));
            if (e.type == Type::slide) setHeld (note->key, true);
        }
    }
}

void PlayedKeys::releaseAll()
{
    for (std::size_t i = 0; i < numHeld; ++i) setHeld (held[i].key, false);
    numHeld = 0;
}

void PlayedKeys::setHeld (std::uint8_t key, bool isHeld)
{
    auto& word = words[key];
    word.store ((word.load (std::memory_order_relaxed) & ~1u) | (isHeld ? 1u : 0u), std::memory_order_relaxed);
}

PlayedKeys::Note* PlayedKeys::find (std::int32_t id)
{
    const auto end = held.begin() + (std::ptrdiff_t) numHeld, found = std::find_if (held.begin(), end, [id] (auto& n) { return n.id == id; });
    return found != end ? &*found : nullptr;
}

bool PlayedKeys::isAnyOn (std::uint8_t key) const
{
    return std::any_of (held.begin(), held.begin() + (std::ptrdiff_t) numHeld, [key] (auto& n) { return n.key == key; });
}
}
