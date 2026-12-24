#include "ArpOrder.h"
#include "dsp/core/Random.h"
#include <algorithm>
#include <numeric>
#include <utility>

namespace daw::dsp::arp
{
namespace
{
constexpr int maxPlaces = 160;

int upAndBack (std::int64_t count, int size)
{
    const int turn = std::max (1, 2 * size - 2), at = (int) (count % turn);
    return at < size ? at : turn - at;
}

/** From both ends to the middle. */
int inwards (int at, int size)      { return at % 2 == 0 ? at / 2 : size - 1 - at / 2; }

using Deck = std::array<int, maxPlaces>;

void deal (Deck& deck, int size, std::uint64_t seed, std::int64_t round)
{
    std::iota (deck.begin(), deck.begin() + size, 0);
    for (int i = size - 1; i > 0; --i)
    {
        const auto chance = (double) Random::hash (seed + 0x51ed, (std::uint64_t) (round * maxPlaces + i)) * 0.5 + 0.5;
        std::swap (deck[(std::size_t) i], deck[(std::size_t) std::min (i, (int) (chance * (i + 1)))]);
    }
}

/** Every note once before any comes again. */
int shuffled (std::int64_t count, int size, std::uint64_t seed)
{
    const auto round = count / size;
    const auto at = (std::size_t) (count % size);
    Deck deck;
    deal (deck, size, seed, round);

    // The first of a round must not be the last of the one before. With two notes that would leave no choice at all.
    if (round > 0 && size > 2 && at < 2)
    {
        Deck before;
        deal (before, size, seed, round - 1);
        if (before[(std::size_t) size - 1] == deck[0]) std::swap (deck[0], deck[1]);
    }

    return deck[at];
}
}

int placeAt (Order order, std::int64_t count, int size, std::uint64_t seed, std::int64_t roll, int lastPlace)
{
    size = std::clamp (size, 1, maxPlaces);
    count = std::max<std::int64_t> (0, count);
    const int at = (int) (count % size);
    const auto chance = Random::hash (seed, (std::uint64_t) roll);

    switch (order)
    {
        case Order::up:
        case Order::played:     return at;
        case Order::down:       return size - 1 - at;
        case Order::upDown:     return upAndBack (count, size);
        case Order::downUp:     return size - 1 - upAndBack (count, size);
        case Order::converge:   return inwards (at, size);
        case Order::diverge:    return inwards (size - 1 - at, size);
        case Order::random:     return std::min (size - 1, (int) ((chance * 0.5f + 0.5f) * (float) size));
        case Order::shuffle:    return shuffled (count, size, seed);

        case Order::walk:
        {
            if (lastPlace < 0 || size == 1) return 0;
            const int next = lastPlace + (chance < 0 ? -1 : 1);
            return next < 0 ? 1 : next >= size ? size - 2 : next;
        }
    }

    return at;
}
}
