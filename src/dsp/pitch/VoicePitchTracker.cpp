#include "VoicePitchTracker.h"
#include "dsp/core/Kaiser.h"
#include "dsp/core/Math.h"
#include <bit>

namespace daw::dsp
{
namespace
{
constexpr double wantedRate = 24000, highestNeeded = 4000, hopSeconds = 0.004;
constexpr double silence = 0.0004;                      // -68 dBFS

// How alike two periods must be to begin and to go on as a note.
constexpr double clearEnough = 0.84, stillClear = 0.65;

/** Every pitch halves or doubles far less often than it is measured wrongly. */
constexpr double farJump = 7.0 / 12.0;
}

void VoicePitchTracker::prepare (double sampleRate, VoiceRange range)
{
    factor = std::max (1, (int) std::lround (sampleRate / wantedRate));
    rate = sampleRate / factor;
    hopLength = factor * std::max (1, (int) std::lround (hopSeconds * rate));

    // What lies above the filter would come back down, but only above what is needed.
    taps.resize ((std::size_t) (16 * factor + 1));
    double sum = 0;

    for (std::size_t i = 0; i < taps.size(); ++i)
    {
        const double x = (double) i - 8.0 * factor;
        taps[i] = (float) (sinc (2.8 * highestNeeded / sampleRate * x) * kaiserWindow (x / (8.0 * factor + 1.0), 6.0));
        sum += taps[i];
    }

    for (auto& t : taps)
        t = (float) (t / sum);

    newest.assign (taps.size() * 2, 0.0f);
    shortestLag = (std::size_t) (rate / range.highestHz);
    longestLag = (std::size_t) std::ceil (rate / range.lowestHz) + 2;
    window = longestLag * 5 / 2;
    ring.assign (std::bit_ceil (window * 2), 0.0f);
    recent.assign (window, 0.0f);
    similarity.emplace (window, longestLag + 12);
    reset();
}

void VoicePitchTracker::reset()
{
    std::fill (newest.begin(), newest.end(), 0.0f);
    std::fill (ring.begin(), ring.end(), 0.0f);
    newestAt = 0;
    untilFrame = 0;
    untilHop = hopLength;
    frames = samples = 0;
    period = 0;
    jumps = 0;
    latest = {};
}

double VoicePitchTracker::longestDelay() const
{
    // refine() looks at most two periods back, so its centre is one period old.
    return filterDelay() + hopLength + longestPeriod();
}

bool VoicePitchTracker::push (float x)
{
    // Written twice, so that the last samples always lie in one piece.
    newest[newestAt] = newest[newestAt + taps.size()] = x;
    newestAt = (newestAt + 1) % taps.size();
    ++samples;

    if (--untilFrame <= 0)
    {
        untilFrame = factor;
        float y = 0;

        for (std::size_t i = 0; i < taps.size(); ++i)
            y += taps[i] * newest[newestAt + i];

        ring[(std::size_t) frames++ & (ring.size() - 1)] = y;
    }

    if (--untilHop > 0)
        return false;

    untilHop = hopLength;
    analyse();
    return true;
}

/** The period in frames that the whole window agrees on. */
std::optional<double> VoicePitchTracker::findPeriod() const
{
    double highest = 0;
    similarity->forEachPeak (shortestLag, longestLag, [&] (std::size_t lag) { highest = std::max (highest, similarity->exactSummit (lag).height); });

    if (highest < (latest.isVoiced ? stillClear : clearEnough))
        return {};

    // The first that is nearly as high as the highest, as later ones are multiples of the period. One
    // that goes on where the voice was needs less, and wins if it is clearer than the first.
    double chosen = 0, height = 0;

    similarity->forEachPeak (shortestLag, longestLag, [&] (std::size_t lag)
    {
        const auto top = similarity->exactSummit (lag);
        const bool goesOn = latest.isVoiced && std::abs (std::log2 (top.lag / period)) < 0.12;

        if (top.height >= (goesOn ? 0.8 : 0.9) * highest && (chosen == 0.0 || (goesOn && top.height > height + 0.03)))
        {
            chosen = top.lag;
            height = top.height;
        }
    });

    return chosen > 0.0 ? std::optional (chosen) : std::nullopt;
}

/** Compares the newest stretch of audio with the one a period before it. */
VoicePitchTracker::Fine VoicePitchTracker::refine (double lag) const
{
    const auto length = (std::int64_t) std::clamp (lag, 0.004 * rate, (double) longestLag);
    const auto audio = measured();
    const auto end = frames;

    const auto likeness = [&] (std::int64_t distance)
    {
        double both = 0, here = 1.0e-12, there = 1.0e-12;

        for (auto i = end - length; i < end; ++i)
        {
            const double x = audio.at (i), y = audio.at (i - distance);
            both += x * y;
            here += x * x;
            there += y * y;
        }

        return 2.0 * both / (here + there);
    };

    auto nearest = (std::int64_t) std::lround (lag);
    double before = likeness (nearest - 1), middle = likeness (nearest), after = likeness (nearest + 1);

    // The pitch may have moved since the middle of the long window.
    for (int step = 0; step < 6 && (before > middle || after > middle) && nearest > 3; ++step)
    {
        if (after > before)
        {
            ++nearest;
            before = middle; middle = after; after = likeness (nearest + 1);
        }
        else
        {
            --nearest;
            after = middle; middle = before; before = likeness (nearest - 1);
        }
    }

    const double bend = before - 2.0 * middle + after;
    const double offset = bend < 0.0 ? std::clamp (0.5 * (before - after) / bend, -0.5, 0.5) : 0.0;
    const double exact = (double) nearest + offset;
    return { exact, middle - 0.25 * (before - after) * offset, (double) end - 1.0 - 0.5 * ((double) length - 1.0 + exact) };
}

void VoicePitchTracker::analyse()
{
    const auto audio = measured();

    for (std::size_t i = 0; i < window; ++i)
        recent[i] = audio.at (frames - (std::int64_t) window + (std::int64_t) i);

    const auto now = (double) samples - 1.0 - filterDelay();
    PitchReading next { std::max (latest.time + 1.0, now - 0.5 * (double) factor * period), latest.period, 0, false };

    if (similarity->measure (recent.data()) && similarity->level() > silence)
        if (const auto found = findPeriod())
        {
            const auto fine = refine (*found);
            const bool isFar = latest.isVoiced && std::abs (std::log2 (fine.lag / period)) > farJump;
            jumps = isFar ? jumps + 1 : 0;

            if (fine.clarity > (latest.isVoiced ? stillClear : clearEnough))
            {
                // A single reading that jumps is a mistake; the second one is a new note.
                if (jumps != 1) period = fine.lag;
                next = { std::max (latest.time + 1.0, fine.centre * factor - filterDelay()), period * factor, (float) std::min (1.0, fine.clarity), true };
            }
        }

    if (! next.isVoiced) jumps = 0;
    latest = next;
}
}
