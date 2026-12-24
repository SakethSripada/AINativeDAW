#include "KitKeys.h"
#include <algorithm>

namespace daw::sampled
{
std::vector<KitKey> kitKeys (const SfzSound& sound)
{
    // By the General MIDI drum map.
    static const std::vector<KitKey> drums { { 36, "kick" }, { 38, "snare" }, { 40, "snare 2" }, { 37, "rim" }, { 39, "clap" }, { 42, "closed hat" }, { 44, "pedal hat" }, { 46, "open hat" },
                                             { 41, "low tom" }, { 45, "mid tom" }, { 48, "high tom" }, { 49, "crash" }, { 51, "ride" }, { 54, "tambourine" }, { 56, "cowbell" }, { 70, "maracas" } };

    const auto has = [&] (int key) { return sound.ownKeys[(std::size_t) key]; };
    std::vector<KitKey> found;
    if (std::ranges::all_of (std::initializer_list<int> { 36, 38, 42, 46 }, has))
        std::ranges::copy_if (drums, std::back_inserter (found), has, &KitKey::key);
    return found;
}
}
