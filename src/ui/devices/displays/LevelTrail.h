#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace daw::ui
{
/** How loud a sound was over the last seconds, kept by time and not by frames, so that it reaches back equally far on
    every screen. */
class LevelTrail
{
public:
    static constexpr double step = 1.0 / 60.0;
    static constexpr std::size_t size = 1024;               // seventeen seconds

    /** `now` in seconds only goes up. What lies between two calls gets the later level. */
    void add (double now, float level)
    {
        const auto slot = (std::int64_t) std::floor (now / step);
        const auto from = slot - newest > (std::int64_t) size ? slot - (std::int64_t) size : newest;
        for (auto i = from + 1; i <= slot; ++i) levels[place (i)] = level;
        if (slot == newest && level > levels[place (slot)]) levels[place (slot)] = level;
        newest = slot > newest ? slot : newest;
    }

    /** Before the last one that was added; 0 beyond what is kept. */
    float at (double secondsAgo) const
    {
        const auto back = (std::int64_t) std::floor (secondsAgo / step);
        return back < 0 || back >= (std::int64_t) size || back > newest ? 0.0f : levels[place (newest - back)];
    }

private:
    std::array<float, size> levels {};
    std::int64_t newest = 0;

    static std::size_t place (std::int64_t slot)            { return (std::size_t) slot % size; }
};
}
