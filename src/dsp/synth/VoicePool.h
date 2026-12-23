#pragma once

#include <array>
#include <cstddef>
#include <span>

namespace daw::dsp
{
/** A fixed set of voices. When too many notes sound, the least important voice fades out in
    its own slot while the new note starts in another, so nothing is cut off.

    A voice type provides isActive(), isFading(), isReleased(), importance(), age()
    and fadeOut(). */
template <typename Voice, std::size_t maxPlaying>
class VoicePool
{
public:
    // Room for every voice to be replaced at the same instant.
    static constexpr std::size_t capacity = maxPlaying * 2;

    /** Finds a voice for a new note, replacing others until fewer than `limit` play. */
    Voice& allocate (std::size_t limit)
    {
        while (true)
        {
            std::size_t playing = 0;
            Voice* leastImportant = nullptr;

            for (auto& voice : voices)
                if (voice.isActive() && ! voice.isFading())
                {
                    ++playing;
                    if (leastImportant == nullptr || isLess (voice, *leastImportant))
                        leastImportant = &voice;
                }

            if (playing < limit || leastImportant == nullptr)
                break;

            leastImportant->fadeOut();
        }

        for (auto& voice : voices)
            if (! voice.isActive())
                return voice;

        // Only reached when more than a whole pool is replaced within one fade.
        for (auto& voice : voices)
            if (voice.isFading())
                return voice;

        return voices.front();
    }

    auto begin()            { return voices.begin(); }
    auto end()              { return voices.end(); }
    std::size_t indexOf (const Voice& voice) const      { return (std::size_t) (&voice - voices.data()); }

private:
    /** Released voices go first, then quiet ones, then old ones. */
    static bool isLess (const Voice& a, const Voice& b)
    {
        if (a.isReleased() != b.isReleased())
            return a.isReleased();

        if (a.importance() != b.importance())
            return a.importance() < b.importance();

        return a.age() > b.age();
    }

    std::array<Voice, capacity> voices;
};
}
