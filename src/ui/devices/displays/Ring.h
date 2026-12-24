#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace daw::ui
{
/** Gives a ring another size, as when a page of a device changes. `next` is the place of the oldest. The newest stay,
    and what is missing before them is empty. */
template <class Type>
void keepNewest (std::vector<Type>& ring, std::size_t& next, std::size_t count)
{
    std::vector<Type> kept (count);
    for (std::size_t i = 0; i < std::min (count, ring.size()); ++i) kept[count - 1 - i] = ring[(next + ring.size() - 1 - i) % ring.size()];
    ring = std::move (kept);
    next = 0;
}
}
