#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace daw::dsp::arp
{
enum class Order { up, down, upDown, downUp, played, converge, diverge, random, shuffle, walk };

/** The place, from 0 for the lowest of `size` notes, that comes at a `count` from 0 on. A `played`
    order counts through the keys as they were pressed, so for it this is the place in that list.

    `roll` is what chance depends on: the same number gives the same note. A walk is a step from the
    place it was at last. */
int placeAt (Order, std::int64_t count, int size, std::uint64_t seed, std::int64_t roll, int lastPlace);
}
