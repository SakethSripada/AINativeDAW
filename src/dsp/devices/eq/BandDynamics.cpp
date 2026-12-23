#include "BandDynamics.h"
#include "dsp/core/Math.h"

namespace daw::dsp::eq
{
namespace
{
constexpr double holdSeconds = 0.010;               // covers half a cycle down to 50 Hz
constexpr double kneeDb = 6.0;
constexpr double averageSeconds = 1.5;
constexpr double silenceDb = -70.0;
}

void BandDynamics::PeakHold::prepare (int lengthInTicks)
{
    length = std::clamp (lengthInTicks, 1, (int) entries.size());
    reset();
}

double BandDynamics::PeakHold::next (double value)
{
    ++now;

    if (count > 0 && entries[first].expires <= now)
    {
        first = (first + 1) % entries.size();
        --count;
    }

    while (count > 0 && entries[(first + count - 1) % entries.size()].value <= value)
        --count;

    entries[(first + count) % entries.size()] = { value, now + length };
    ++count;
    return entries[first].value;
}

void BandDynamics::prepare (double ticksPerSecond)
{
    tickRate = ticksPerSecond;
    hold.prepare ((int) std::ceil (holdSeconds * tickRate));
    reset();
}

void BandDynamics::reset()
{
    hold.reset();
    releasing = smoothed = 0;
    averageDb = 0;
    ticksHeard = 0;
}

double BandDynamics::nextGainDb (double peak, const BandSettings& settings)
{
    const double level = 20.0 * std::log10 (std::max (hold.next (peak), 1.0e-6));

    if (level > silenceDb)
    {
        // A plain average until there is enough to forget the oldest part of.
        ticksHeard = std::min (ticksHeard + 1, 1 << 20);
        averageDb += (level - averageDb) * std::max (1.0 / ticksHeard, onePoleCoefficient (averageSeconds, tickRate));
    }

    const double threshold = settings.autoThreshold ? averageDb : settings.thresholdDb;
    const double over = level - threshold;
    double wanted = 0;

    if (over >= kneeDb * 0.5)
        wanted = over;
    else if (over > -kneeDb * 0.5)
        wanted = (over + kneeDb * 0.5) * (over + kneeDb * 0.5) / (2.0 * kneeDb);

    const double range = std::abs (settings.dynamicRangeDb);
    wanted = std::min (wanted, range);

    // Release first, then attack, so the attack never shortens the release.
    const double release = onePoleCoefficient (settings.releaseMs * 0.001, tickRate);
    const double attack = onePoleCoefficient (settings.attackMs * 0.001, tickRate);
    releasing = std::max (wanted, releasing + (wanted - releasing) * release);
    smoothed += (releasing - smoothed) * attack;

    return range > 0 ? settings.dynamicRangeDb * std::min (1.0, smoothed / range) : 0.0;
}
}
