#include "ImpulseShaper.h"
#include "dsp/core/Math.h"
#include "dsp/delay/SincTable.h"
#include "dsp/filter/Svf.h"

namespace daw::dsp
{
namespace
{
constexpr double lowHz = 250, highHz = 4000;

/** Reads the audio `ratio` times as slowly. What wouldn't fit under half the new rate is left out. */
std::vector<float> stretched (const std::vector<float>& input, double ratio, std::size_t longest)
{
    if (input.empty()) return {};
    if (ratio == 1.0) return { input.begin(), input.begin() + (std::ptrdiff_t) std::min (longest, input.size()) };

    const auto& table = SincTable::shared();
    const double cutoff = std::min (1.0, ratio), reach = 16 / cutoff;
    std::vector<float> output (std::min (longest, std::max<std::size_t> (1, (std::size_t) ((double) input.size() * ratio))));

    for (std::size_t i = 0; i < output.size(); ++i)
    {
        const double at = (double) i / ratio;
        const auto first = (std::size_t) std::max (0.0, std::ceil (at - reach)), last = std::min (input.size(), (std::size_t) (at + reach) + 1);
        float sum = 0;
        for (auto n = first; n < last; ++n) sum += input[n] * table.prototypeAt (((double) n - at) * cutoff);
        output[i] = sum * (float) cutoff;
    }

    return output;
}

/** A low-pass that delays nothing, because it runs over the audio in both directions. */
std::vector<float> lowsOf (const std::vector<float>& input, double hz, double sampleRate)
{
    auto output = input;

    for (const double q : { 0.5411961, 1.3065630 })
    {
        const auto shape = Svf::Coefficients::lowPass (hz, q, sampleRate);
        Svf forward, backward;
        for (auto& x : output) x = (float) forward.process (x, shape);
        for (auto i = output.size(); i-- > 0;) output[i] = (float) backward.process (output[i], shape);
    }

    return output;
}

/** The energy of a band in stretches of 10 ms, all paths together. */
std::vector<double> energiesOf (const std::array<std::vector<float>, 4>& paths, std::size_t step)
{
    std::size_t longest = 0;
    for (auto& p : paths) longest = std::max (longest, p.size());
    std::vector<double> energy (longest / step + 1);
    for (auto& p : paths) for (std::size_t i = 0; i < p.size(); ++i) energy[i / step] += (double) p[i] * p[i];
    return energy;
}

/** How a sound dies away: where it is loudest, where it reaches the noise under it, and how many stretches
    it takes to fall by 60 dB. */
struct Fall { std::size_t loudest = 0, floor = 0; double steps = 1; };

Fall fallOf (const std::vector<double>& energy)
{
    Fall fall;
    const auto last = energy.size() - 1;
    fall.loudest = (std::size_t) (std::max_element (energy.begin(), energy.end()) - energy.begin());
    double noise = 0;
    const auto numQuiet = std::max<std::size_t> (1, energy.size() / 10);
    for (std::size_t i = last + 1 - numQuiet; i <= last; ++i) noise += energy[i] / (double) numQuiet;

    fall.floor = last;
    while (fall.floor > fall.loudest + 1 && energy[fall.floor] < 10 * noise) --fall.floor;

    // The energy that is still to come falls as steadily as the sound itself, without its ups and downs.
    double left = 0;
    std::vector<double> remaining (fall.floor + 1);
    for (auto i = fall.floor + 1; i-- > fall.loudest;) remaining[i] = left += energy[i];
    const auto decibels = [&] (std::size_t i) { return 10 * std::log10 (std::max (1.0e-30, remaining[i] / remaining[fall.loudest])); };
    const auto when = [&] (double db)
    {
        auto i = fall.loudest;
        while (i < fall.floor && decibels (i) > db) ++i;
        return i;
    };

    // A loud beginning falls faster than the room behind it. The slower of the two is what there is to change.
    const auto start = when (-5), middle = when (-25), late = std::max (start, fall.loudest + (fall.floor - fall.loudest) * 4 / 5);
    const double early = 3.0 * (double) (middle - start), whole = late > start ? 60.0 * (double) (late - start) / std::max (1.0, decibels (start) - decibels (late)) : 0;
    fall.steps = std::max ({ 3.0, early, whole });
    return fall;
}

/** What to multiply each stretch with so that the sound takes `decay` times as long to die. */
std::vector<double> gainsFor (const std::vector<double>& energy, const Fall& fall, double decay)
{
    std::vector<double> gains (energy.size() + 1, 1.0);
    const double perStep = -3 / fall.steps, change = perStep * (1 / decay - 1);

    for (std::size_t i = 0; i < gains.size(); ++i)
    {
        // A longer decay lifts what is there. Under the noise of a recording there is nothing to lift, so from there on it only falls.
        const auto lifted = decay > 1 ? std::min (i, fall.floor) : i, after = i - lifted;
        gains[i] = std::pow (10.0, change * (double) lifted + perStep / decay * (double) after);

        // However uneven the sound is, nothing gets louder than an even fall from its loudest place.
        if (decay > 1 && i < energy.size() && i > fall.loudest && energy[i] > 0)
            gains[i] = std::min (gains[i], std::max (1.0, std::sqrt (energy[fall.loudest] / energy[i]) * std::pow (10.0, perStep / decay * (double) (i - fall.loudest))));
    }

    return gains;
}

/** The mean square of what comes out for noise with as much energy in each octave as in the next, compared with what went in. */
double loudnessOf (const std::vector<float>& response)
{
    // Three poles that fall by 3 dB per octave together.
    double a = 0, b = 0, c = 0, sum = 0, own = 0, pa = 0, pb = 0, pc = 0;
    const auto pink = [] (double& x, double& y, double& z, double in)
    {
        x = 0.99765 * x + in * 0.0990460;
        y = 0.96300 * y + in * 0.2965164;
        z = 0.57000 * z + in * 1.0526913;
        return x + y + z + in * 0.1848;
    };

    // The filter rings on after a short response.
    constexpr int ringing = 20000;
    for (const float in : response)    { const double y = pink (a, b, c, in); sum += y * y; }
    for (int i = 0; i < ringing; ++i)  { const double y = pink (a, b, c, 0); sum += y * y; }
    for (int i = 0; i <= ringing; ++i) { const double y = pink (pa, pb, pc, i == 0 ? 1 : 0); own += y * y; }
    return sum / own;
}

std::shared_ptr<const ImpulseOutline> outlineOf (const std::array<std::vector<float>, 4>& paths, std::size_t length, std::size_t whole, double sampleRate)
{
    auto outline = std::make_shared<ImpulseOutline>();
    outline->seconds = (double) length / sampleRate;
    outline->wholeSeconds = (double) whole / sampleRate;
    constexpr std::array<std::size_t, 4> ear { 0, 1, 0, 1 };
    float highest = 1.0e-9f;

    for (std::size_t p = 0; p < paths.size(); ++p)
        for (std::size_t i = 0; i < paths[p].size(); ++i)
        {
            auto& column = outline->levels[ear[p]][i * ImpulseOutline::numColumns / length];
            column = std::max (column, std::abs (paths[p][i]));
            highest = std::max (highest, column);
        }

    for (auto& side : outline->levels) for (auto& x : side) x = gainToDb (x / highest);
    return outline;
}
}

void ImpulseShaper::load (const ImpulsePtr& wanted, double size, double sampleRate, double mostSeconds)
{
    if (source == wanted && loadedSize == size && rate == sampleRate) return;

    source = wanted;
    loadedSize = size;
    rate = sampleRate;
    for (std::size_t p = 0; p < loaded.size(); ++p) loaded[p] = stretched (source->paths[p], size * rate / source->sampleRate, (std::size_t) (mostSeconds * rate));
    for (auto& band : bands) for (auto& path : band) path.clear();
}

void ImpulseShaper::split()
{
    if (! bands[0][0].empty()) return;

    for (std::size_t p = 0; p < loaded.size(); ++p)
    {
        bands[0][p] = lowsOf (loaded[p], lowHz, rate);
        bands[1][p] = lowsOf (loaded[p], highHz, rate);
        bands[2][p] = loaded[p];
        for (std::size_t i = 0; i < loaded[p].size(); ++i)
        {
            bands[2][p][i] -= bands[1][p][i];
            bands[1][p][i] -= bands[0][p][i];
        }
    }

    for (std::size_t b = 0; b < numBands; ++b) energies[b] = energiesOf (bands[b], stepSize());
}

ShapedImpulse ImpulseShaper::shape (const ImpulsePtr& wanted, const ImpulseShape& s, double sampleRate, double mostSeconds)
{
    load (wanted, s.size, sampleRate, mostSeconds);
    const bool isCrossed = s.isTrueStereo && source->hasCrossPaths();
    const std::size_t numPaths = isCrossed ? 4 : 2;
    Paths result;

    if (const std::array decays { s.decay * s.lowDecay, s.decay, s.decay * s.highDecay }; decays != std::array { 1.0, 1.0, 1.0 })
    {
        split();
        const auto step = stepSize();
        for (std::size_t p = 0; p < numPaths; ++p) result[p].assign (loaded[p].size(), 0.0f);

        for (std::size_t b = 0; b < numBands; ++b)
        {
            const auto gains = gainsFor (energies[b], fallOf (energies[b]), decays[b]);
            for (std::size_t p = 0; p < numPaths; ++p)
                for (std::size_t i = 0; i < loaded[p].size(); ++i)
                {
                    const auto at = i / step;
                    const double along = (double) (i - at * step) / (double) step;
                    result[p][i] += bands[b][p][i] * (float) (gains[at] + along * (gains[at + 1] - gains[at]));
                }
        }
    }
    else for (std::size_t p = 0; p < numPaths; ++p) result[p] = loaded[p];

    float peak = 0;
    std::size_t length = 0;
    for (auto& path : result) for (const float x : path) peak = std::max (peak, std::abs (x));
    for (auto& path : result) for (auto i = path.size(); i-- > length;) if (std::abs (path[i]) > peak * 1.0e-5f) length = i + 1;

    // What ends by itself needs no help. Something that is cut off fades out.
    const bool isCut = s.length < 1 || length == loaded[0].size();
    const auto shortest = (std::size_t) (0.005 * rate), whole = length;
    length = std::max (std::min (length, shortest), (std::size_t) ((double) length * s.length));
    const auto fade = isCut ? std::min (length, std::max ((std::size_t) (0.002 * rate), length / 25)) : 0, rise = std::min (length, (std::size_t) (s.attackSeconds * rate));
    double power = 0;

    for (auto& path : result)
    {
        if (path.empty()) continue;
        path.resize (length);
        for (std::size_t i = 0; i < rise; ++i) path[i] *= 0.5f - 0.5f * (float) std::cos (pi * (double) i / (double) rise);
        for (std::size_t i = 0; i < fade; ++i) path[length - 1 - i] *= 0.5f - 0.5f * (float) std::cos (pi * ((double) i + 0.5) / (double) fade);
        if (s.isReversed) std::reverse (path.begin(), path.end());
        power += 0.5 * loudnessOf (path);
    }

    const auto gain = (float) (1 / std::sqrt (std::max (1.0e-20, power)));
    for (auto& path : result) for (auto& x : path) x *= gain;

    const std::array<std::span<const float>, 4> spans { result[0], result[1], result[2], result[3] };
    return { std::make_shared<ConvolutionKernel> (spans, (int) (mostSeconds * rate)), outlineOf (result, length, whole, rate) };
}
}
