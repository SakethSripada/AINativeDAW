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

/** A rough voice stumbles over single periods without ending. For so many seconds it goes on at the pitch it had,
    as long as two periods are a little alike and about as long as before. */
constexpr double barelyClear = 0.2, roughness = 0.06, longestDoubt = 0.05;

/** Two uneven periods of a rough voice can be more like the next two than one is like the next, but not for long. */
constexpr double longestChance = 0.03;

/** Every pitch halves or doubles far less often than it is measured wrongly. */
constexpr double farJump = 7.0 / 12.0;

/** Where the mouth lifts the second harmonic far above the first, a voice nearly repeats after half a period.
    Noise and movement make two periods less alike, never much more, so a clear gain gives the whole period away.
    A pitch that has been going on is given up less easily. */
bool isTruePeriod (SelfSimilarity::Summit longer, SelfSimilarity::Summit shorter, bool isShorterKnown)
{
    const double times = longer.lag / shorter.lag, unlike = 1.0 - shorter.height, rest = 1.0 - longer.height;
    return times < 3.2 && std::abs (times - std::round (times)) < 0.04 * times && unlike - rest > 0.012 && rest < (isShorterKnown ? 0.2 : 0.35) * unlike;
}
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
    jumps = longer = unclear = 0;
    latest = {};
}

double VoicePitchTracker::longestDelay() const
{
    // refine() looks at most two periods back, so its center is one period old.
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
    analyze();
    return true;
}

/** The period in frames that the whole window agrees on. */
VoicePitchTracker::Found VoicePitchTracker::findPeriod() const
{
    double highest = 0;
    similarity->forEachPeak (shortestLag, longestLag, [&] (std::size_t lag) { highest = std::max (highest, similarity->exactSummit (lag).height); });

    if (highest < (latest.isVoiced ? stillClear : clearEnough))
        return { 0, 0 };

    // The first that is nearly as high as the highest, as later ones are multiples of the period. One
    // that goes on where the voice was needs less, and wins if it is clearer than the first.
    double chosen = 0, height = 0, known = 0;
    bool isKnown = false;

    similarity->forEachPeak (shortestLag, longestLag, [&] (std::size_t lag)
    {
        const auto top = similarity->exactSummit (lag);
        const bool goesOn = latest.isVoiced && std::abs (std::log2 (top.lag / period)) < 0.12;

        if (top.height >= (goesOn ? 0.8 : 0.9) * highest && (chosen == 0.0 || (goesOn && top.height > height + 0.03) || isTruePeriod (top, { chosen, height }, isKnown)))
        {
            known = goesOn ? 0.0 : isKnown ? chosen : known;
            chosen = top.lag;
            height = top.height;
            isKnown = goesOn;
        }
    });

    return { chosen, known };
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

    auto nearest = (int) std::lround (lag);
    double before = likeness (nearest - 1), middle = likeness (nearest), after = likeness (nearest + 1);

    // The pitch may have moved since the middle of the long window, and no period of a rough voice is quite like the next.
    const int most = std::max (6, nearest / 25);

    for (int step = 0; step < most && (before > middle || after > middle) && nearest > 3; ++step)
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

    // In one that stumbles there are lower tops on the way to the right one.
    if (middle < stillClear)
    {
        const auto first = std::max (4, (int) (lag * (1.0 - roughness))), last = (int) (lag * (1.0 + roughness));

        for (int distance = first; distance <= last; ++distance)
            if (const double alike = likeness (distance); alike > middle)
            {
                nearest = distance;
                middle = alike;
            }

        before = likeness (nearest - 1);
        after = likeness (nearest + 1);
    }

    const double bend = before - 2.0 * middle + after;
    const double offset = bend < 0.0 ? std::clamp (0.5 * (before - after) / bend, -0.5, 0.5) : 0.0;
    const double exact = (double) nearest + offset;
    return { exact, middle - 0.25 * (before - after) * offset, (double) end - 1.0 - 0.5 * ((double) length - 1.0 + exact) };
}

void VoicePitchTracker::analyze()
{
    const auto audio = measured();

    for (std::size_t i = 0; i < window; ++i)
        recent[i] = audio.at (frames - (std::int64_t) window + (std::int64_t) i);

    const auto now = (double) samples - 1.0 - filterDelay();
    PitchReading next { std::max (latest.time + 1.0, now - 0.5 * (double) factor * period), latest.period, 0, false };
    bool isClear = false;

    if (similarity->measure (recent.data()) && similarity->level() > silence)
    {
        // The periods in the long window can differ too much when a voice is rough. Then the last one is tried again.
        auto found = findPeriod();
        longer = found.known > 0.0 ? longer + 1 : 0;
        if (longer > 0 && longer * hopLength < longestChance * rate * factor) found.lag = found.known;

        // While that goes on, the voice is also picked up again where it was if it was lost for a moment.
        const bool isInDoubt = period > 0.0 && unclear * hopLength < longestDoubt * rate * factor;

        if (found.lag > 0.0 || latest.isVoiced || isInDoubt)
        {
            const auto fine = refine (found.lag > 0.0 ? found.lag : period);
            const bool isFar = latest.isVoiced && std::abs (std::log2 (fine.lag / period)) > farJump;
            jumps = isFar ? jumps + 1 : 0;

            isClear = found.lag > 0.0 && fine.clarity > (latest.isVoiced ? stillClear : clearEnough);

            if (isClear || (isInDoubt && fine.clarity > (latest.isVoiced ? barelyClear : stillClear) && std::abs (fine.lag / period - 1.0) < roughness))
            {
                // A single reading that jumps is a mistake; the second one is a new note.
                if (jumps != 1 && isClear) period = fine.lag;
                next = { std::max (latest.time + 1.0, fine.center * factor - filterDelay()), period * factor, (float) std::min (1.0, fine.clarity), true };
            }
        }
    }

    if (! next.isVoiced) jumps = 0;
    unclear = isClear ? 0 : std::min (unclear + 1, 1000);
    latest = next;
}
}
