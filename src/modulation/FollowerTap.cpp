#include "FollowerTap.h"

namespace daw::modulation
{
void FollowerTap::prepare (double newSampleRate)
{
    if (sampleRate == newSampleRate) return;
    sampleRate = newSampleRate;
    filter.prepare (sampleRate);
    powerCoefficient = dsp::onePoleCoefficient (0.01, sampleRate);
    fastSettings.setAttack (0.0005, sampleRate);
    fastSettings.setRelease (0.02, sampleRate);
    slowSettings.setAttack (0.03, sampleRate);
    slowSettings.setRelease (0.1, sampleRate);
    apply (settings);
    forget();
}

void FollowerTap::forget()
{
    for (auto& l : levels) l.place = nowhere;
    latest = 0;
    expected = nowhere;
    isFresh = true;
    ballistics.reset();
    fast.reset();
    slow.reset();
    power = 0;
    holdLeft = 0;
    isRising = false;
}

void FollowerTap::update (const FollowerSettings& s)
{
    if (s != settings) apply (s);

    // There is nothing to glide from yet.
    if (std::exchange (isFresh, false)) filter.reset();
}

void FollowerTap::apply (const FollowerSettings& s)
{
    settings = s;
    ballisticSettings.setAttack (s.attack, sampleRate);
    ballisticSettings.setRelease (s.release, sampleRate);
    filter.setSettings ({ .highPassHz = s.lowCut, .lowPassHz = s.highCut });
}

void FollowerTap::remember (std::int64_t place)
{
    auto& l = levels[(std::size_t) ((std::uint64_t) place % numLevels)];
    l.value.store ((float) level(), std::memory_order_relaxed);
    l.place.store (place, std::memory_order_release);
}

float FollowerTap::levelAt (std::int64_t position) const
{
    // A device can ask for a little before the place where playback began.
    constexpr int furthest = 8;

    for (auto place = placeOf (position), last = place + furthest; place < last; ++place)
    {
        const auto& l = levels[(std::size_t) ((std::uint64_t) place % numLevels)];
        if (l.place.load (std::memory_order_acquire) == place) return l.value.load (std::memory_order_relaxed);
    }

    return 0.0f;
}

double FollowerTap::targetFor (double loudness)
{
    if (settings.mode == FollowerMode::rms)
    {
        power += powerCoefficient * (loudness * loudness - power);
        return std::min (1.0, std::sqrt (std::max (0.0, power)));
    }

    if (settings.mode == FollowerMode::peak) return std::min (1.0, loudness);

    constexpr double quietest = 0.01, rise = 2.0;
    const bool wasQuiet = fast.current() <= slow.current() * rise;
    fast.next (loudness, fastSettings);
    slow.next (loudness, slowSettings);

    if (wasQuiet && fast.current() > slow.current() * rise && fast.current() > quietest) isRising = true;
    if (level() > 0.98) isRising = false;
    return isRising ? 1.0 : 0.0;
}

void FollowerTap::measure (const float* left, const float* right, int numSamples)
{
    std::array<float, interval> l, r;
    std::copy_n (left, numSamples, l.begin());
    std::copy_n (right, numSamples, r.begin());
    float* const channels[] { l.data(), r.data() };
    filter.process (channels, numSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        const double heard = std::max (std::abs (l[(std::size_t) i]), std::abs (r[(std::size_t) i])) * settings.gain;
        double target = targetFor (std::isfinite (heard) ? heard : 0.0);

        if (target >= level()) holdLeft = (int) (settings.hold * sampleRate);
        else if (holdLeft > 0) { --holdLeft; target = level(); }

        ballistics.next (target, ballisticSettings);
    }
}
}
