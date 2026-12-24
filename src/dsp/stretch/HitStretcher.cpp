#include "HitStretcher.h"
#include "dsp/core/Math.h"
#include <limits>

namespace daw::dsp
{
namespace
{
constexpr double keptSeconds = 0.045, overlapSeconds = 0.0015;
constexpr std::int64_t never = std::numeric_limits<std::int64_t>::max() / 4;

/** Short, as what is left of a hit is mostly noise that changes fast. */
int sizeFor (double sampleRate)
{
    int size = 256;
    while (size < sampleRate * 0.03) size *= 2;
    return size;
}
}

/** Beyond its end a hit rings on as a mirror image of how it rang. */
void HitStretcher::Alone::read (std::int64_t start, int count, float* const* destination)
{
    source.read (start, count, destination);
    const auto silent = (int) std::clamp<std::int64_t> (from - start, 0, count);
    for (int c = 0; c < channels(); ++c) std::fill_n (destination[c], silent, 0.0f);

    const auto beyond = std::clamp<std::int64_t> (to - start, 0, count);
    const auto length = std::max<std::int64_t> (1, to - ringsFrom);
    if (beyond >= count) return;

    // Read in one go from the first place that is needed.
    const auto n = (int) (count - beyond), needed = (int) std::min<std::int64_t> (length, start + count - to + 1);
    std::vector<float> ring[maxChannels];
    float* pointers[maxChannels] {};
    for (int c = 0; c < channels(); ++c) { ring[c].resize ((std::size_t) needed); pointers[c] = ring[c].data(); }
    source.read (to - needed, needed, pointers);

    for (int i = 0; i < n; ++i)
    {
        const auto past = start + beyond + i - to, turn = past % (2 * needed), back = turn < needed ? turn : 2 * needed - 1 - turn;
        for (int c = 0; c < channels(); ++c) destination[c][beyond + i] = ring[c][(std::size_t) (needed - 1 - back)];
    }
}

/** The next hit can be a little earlier than it was found, which is only heard if this one comes to it too soon. One
    that keeps its length goes into the next as it was recorded. */
HitStretcher::Hit::Hit (Recording& r, TimeMap m, int n, std::int64_t in, std::int64_t nextIn, std::int64_t out, std::int64_t nextOut, int overlap)
    : map (std::move (m)), sound (r, in - overlap, nextOut - out == nextIn - in ? nextIn : nextIn - overlap / 4, in + (nextIn - in) / 2), vocoder (sound, map, n, out - overlap), end (nextOut) {}

HitStretcher::HitStretcher (Recording& s, const TimeMap& m, std::vector<double> frames)
    : source (s), attacks (std::move (frames)), map (m), size (sizeFor (s.sampleRate())), overlap ((int) (s.sampleRate() * overlapSeconds))
{
    for (auto& a : attacks) a = std::round (a);
    for (auto& f : faded) f.resize ((std::size_t) overlap);
    while (next < attacks.size() && outputOf (next) <= 0) ++next;

    // What comes before the first hit counts as one as well.
    const bool isLast = next >= attacks.size();
    current = next > 0 ? begin (next - 1)
                       : std::make_unique<Hit> (source, map, size, -never, isLast ? never : (std::int64_t) attacks[next], 0, isLast ? never : outputOf (next), overlap);

    // It begins before the start.
    float* const pointers[] = { faded[0].data(), faded[1].data() };
    for (auto early = overlap - (next > 0 ? outputOf (next - 1) : 0); early > 0; early -= overlap) current->vocoder.read ((int) std::min<std::int64_t> (early, overlap), pointers);
}

std::int64_t HitStretcher::outputOf (std::size_t attack) const      { return std::llround (map.outputAt (attacks[attack])); }

std::unique_ptr<HitStretcher::Hit> HitStretcher::begin (std::size_t attack) const
{
    // After the last one there is time to get back to where the map goes.
    const bool isLast = attack + 1 >= attacks.size();
    const double kept = keptSeconds * source.sampleRate(), at = attacks[attack], until = isLast ? at + 6 * kept : attacks[attack + 1];
    return std::make_unique<Hit> (source, map.between (at, until, kept), size, (std::int64_t) at, isLast ? never : (std::int64_t) until,
                                  outputOf (attack), isLast ? never : outputOf (attack + 1), overlap);
}

void HitStretcher::read (int count, float* const* destination)
{
    const int channels = source.channels();

    for (int done = 0; done < count;)
    {
        float* const pointers[] = { destination[0] + done, channels > 1 ? destination[1] + done : nullptr };
        const auto fadesFrom = std::max (position, current->end - overlap);
        const auto n = (int) std::min<std::int64_t> (count - done, (position < fadesFrom ? fadesFrom : current->end) - position);
        current->vocoder.read (n, pointers);

        if (position == fadesFrom)
        {
            // The next hit begins early enough to fade it in over the end of this one.
            const auto at = (int) (position - (current->end - overlap));
            float* const fade[] = { faded[0].data(), faded[1].data() };

            if (following == nullptr)
            {
                following = begin (next);
                if (at > 0) following->vocoder.read (at, fade);
            }

            following->vocoder.read (n, fade);
            for (int c = 0; c < channels; ++c)
                for (int i = 0; i < n; ++i) pointers[c][i] += ((float) (at + i) + 0.5f) / (float) overlap * (fade[c][i] - pointers[c][i]);
        }

        position += n;
        done += n;

        if (position == current->end)
        {
            current = std::move (following);
            ++next;
        }
    }
}
}
