#include "dsp/synth/FactorySounds.h"
#include "dsp/core/Math.h"
#include "dsp/core/Random.h"
#include "dsp/filter/Svf.h"
#include <complex>
#include <functional>

namespace daw::dsp
{
namespace
{
constexpr double rate = 48000, middleC = 261.6255653, highest = 21000;

struct Sound
{
    explicit Sound (double seconds) : left ((std::size_t) (seconds * rate)), right (left.size()) {}
    std::size_t size() const                        { return left.size(); }
    double seconds() const                          { return (double) size() / rate; }

    std::vector<float> left, right;
};

double seconds (std::size_t i)                      { return (double) i / rate; }

/** Rises within a time, smoothly. */
double rise (double t, double time)                 { return t >= time ? 1.0 : 0.5 - 0.5 * std::cos (pi * t / time); }

/** Adds a sine whose pitch and level follow functions of time, which are read every 32 samples. */
template <typename Pitch, typename Level>
void addSine (Sound& s, double phase, double pan, Pitch&& hzAt, Level&& levelAt)
{
    constexpr std::size_t step = 32;
    const float toLeft = (float) std::sqrt (1.0 - pan), toRight = (float) std::sqrt (1.0 + pan);
    std::complex<double> turn = std::polar (1.0, phase);
    double level = levelAt (0.0);

    for (std::size_t start = 0; start < s.size(); start += step)
    {
        const double hz = hzAt (seconds (start)), next = hz < highest ? levelAt (seconds (start + step)) : 0.0;
        const auto advance = std::polar (1.0, twoPi * hz / rate);

        for (std::size_t i = start; i < std::min (start + step, s.size()); ++i)
        {
            const auto x = (float) (turn.imag() * level);
            s.left[i] += toLeft * x;
            s.right[i] += toRight * x;
            turn *= advance;
            level += (next - level) / (double) (start + step - i);
        }
    }
}

struct Mode { double ratio, level, decay; };        // the decay is the time to fall by 60 dB

/** Something struck: each mode rings at its own pitch and dies away in its own time. */
Sound struck (double length, std::span<const Mode> modes, double knock, std::uint64_t seed)
{
    Sound s (length);
    Random random (seed);

    for (auto& m : modes)
    {
        const double pan = 0.5 * random.bipolar();
        addSine (s, 0.0, pan, [&] (double) { return middleC * m.ratio; },
                 [&] (double t) { return m.level * rise (t, 0.001) * std::pow (10.0, -3.0 * t / m.decay) * rise (s.seconds() - t, 0.05); });
    }

    Svf filter;
    const auto c = Svf::Coefficients::bandPass (1800, 0.7, rate);
    for (std::size_t i = 0; i < 2400; ++i)
    {
        const auto x = (float) (knock * filter.process (random.bipolar(), c) * rise (seconds (i), 0.0005) * std::exp (-seconds (i) * 220.0));
        s.left[i] += x;
        s.right[i] += x;
    }

    return s;
}

/** A plucked or hammered string: stiff, so its partials are sharp, with the higher ones gone sooner. */
Sound string (double length, double stiffness, double tilt, double place, double decay, double damping, double beating)
{
    Sound s (length);

    for (int h = 1; h < 60; ++h)
    {
        const double hz = middleC * h * std::sqrt (1.0 + stiffness * h * h);
        const double level = std::pow (h, -tilt) * std::abs (std::sin (pi * place * h));
        const double lasts = decay / (1.0 + damping * (h - 1));

        // Two strings, or two ways in which one swings.
        for (int side : { -1, 1 })
            addSine (s, 0.0, 0.3 * side, [&] (double) { return hz + beating * side * std::sqrt (h); },
                     [&] (double t) { return level * rise (t, 0.0015) * std::pow (10.0, -3.0 * t / (lasts * (side < 0 ? 1.0 : 1.7))) * rise (s.seconds() - t, 0.1); });
    }

    return s;
}

using Weight = std::function<double (double hz, double t)>;

/** Players in unison, each a little off and with a vibrato of its own. The weight shapes the harmonics. */
Sound ensemble (double length, int players, double detuneCents, double vibratoCents, double attack, const Weight& weight, std::uint64_t seed)
{
    Sound s (length);
    Random random (seed);

    for (int player = 0; player < players; ++player)
    {
        const double cents = players > 1 ? detuneCents * random.bipolar() : 0.0, speed = 4.8 + 0.9 * random.bipolar(), begin = random.unipolar();
        const double pan = players > 1 ? 1.4 * player / (players - 1) - 0.7 : 0.0;

        for (int h = 1; middleC * h < 12000; ++h)
        {
            const double phase = twoPi * random.unipolar();
            const auto hzAt = [&] (double t) { return middleC * h * std::exp2 ((cents + vibratoCents * rise (t, 0.8) * std::sin (twoPi * (speed * t + begin))) / 1200.0); };
            addSine (s, phase, pan, hzAt, [&] (double t) { return weight (hzAt (t), t) / players * rise (t, attack) * rise (length - t, 0.15); });
        }
    }

    return s;
}

double bump (double hz, double center, double width)    { const double x = (hz - center) / width; return std::exp (-x * x); }

/** The resonances of a sung vowel, from a over e, i and o to u, and what a voice puts into them. */
double sung (double hz, double vowel)
{
    static constexpr double formants[5][3] { { 750, 1150, 2700 }, { 480, 1850, 2550 }, { 300, 2250, 3000 }, { 480, 850, 2500 }, { 330, 750, 2300 } };
    const double place = std::clamp (vowel, 0.0, 3.999);
    const auto from = (int) place;
    const auto at = [&] (int i) { return std::lerp (formants[from][i], formants[from + 1][i], place - from); };
    return (bump (hz, at (0), 120) + 0.5 * bump (hz, at (1), 150) + 0.3 * bump (hz, at (2), 250) + 0.02) * std::sqrt (middleC / hz);
}

/** Noise through a band that moves. Left and right differ. */
Sound noiseBand (double length, double q, const std::function<double (double)>& hzAt, const std::function<double (double)>& levelAt, std::uint64_t seed)
{
    Sound s (length);

    for (auto* channel : { &s.left, &s.right })
    {
        Random random (seed++);
        Svf filter;
        for (std::size_t i = 0; i < s.size(); ++i)
        {
            const double t = seconds (i);
            (*channel)[i] = (float) (filter.process (random.bipolar(), Svf::Coefficients::bandPass (hzAt (t), q, rate)) * levelAt (t));
        }
    }

    return s;
}

void add (Sound& to, const Sound& from, float level)
{
    for (std::size_t i = 0; i < std::min (to.size(), from.size()); ++i)
    {
        to.left[i] += level * from.left[i];
        to.right[i] += level * from.right[i];
    }
}

/** Short rings strewn over time: drops or sparks. */
Sound drops (double length, double perSecond, double lowHz, double highHz, double decay, std::uint64_t seed)
{
    Sound s (length);
    Random random (seed);

    for (int i = 0; i < (int) (length * perSecond); ++i)
    {
        const auto start = (std::size_t) (random.unipolar() * (float) s.size());
        const double hz = lowHz * std::pow (highHz / lowHz, random.unipolar()), level = std::pow (random.unipolar(), 3.0), pan = 0.9 * random.bipolar();
        const double lasts = decay * (0.5 + random.unipolar());

        for (std::size_t n = 0; n < (std::size_t) (lasts * rate) && start + n < s.size(); ++n)
        {
            const double t = seconds (n), x = level * rise (t, 0.0004) * std::exp (-7.0 * t / lasts) * std::sin (twoPi * hz * t * (1.0 + 0.5 * t / lasts));
            s.left[start + n] += (float) (x * std::sqrt (1.0 - pan));
            s.right[start + n] += (float) (x * std::sqrt (1.0 + pan));
        }
    }

    return s;
}

Sound blownBottle()
{
    auto s = noiseBand (3, 18, [] (double t) { return middleC * (1.0 + 0.004 * std::sin (twoPi * 4.5 * t)); }, [] (double t) { return 2.5 * rise (t, 0.09) * rise (3.0 - t, 0.2); }, 21);
    addSine (s, 0, 0, [] (double t) { return middleC * (1.0 + 0.004 * std::sin (twoPi * 4.5 * t)); }, [] (double t) { return 0.6 * rise (t, 0.12) * rise (3.0 - t, 0.2); });
    add (s, noiseBand (3, 1.2, [] (double) { return 2600.0; }, [] (double t) { return (0.15 + 0.5 * std::exp (-t * 14.0)) * rise (t, 0.02) * rise (3.0 - t, 0.2); }, 23), 0.35f);
    return s;
}

/** One harmonic after the other lights up, which gives every place of the sound a color of its own. */
Sound harmonicClimb()
{
    Sound s (4);
    for (int h = 1; h <= 24; ++h)
    {
        const double at = 4.0 * (h - 1) / 24.0;
        addSine (s, h, h % 2 == 0 ? 0.4 : -0.4, [h] (double) { return middleC * h; },
                 [&] (double t) { return (h == 1 ? 0.25 : 0.0) * rise (t, 0.05) * rise (4.0 - t, 0.1) + 0.8 * bump (t, at + 0.15, 0.2) / std::sqrt (h) * rise (t, 0.02) * rise (4.0 - t, 0.05); });
    }
    return s;
}

/** Chords of an old keyboard on a tape that runs unevenly. */
Sound wornTape()
{
    Sound s (4);
    const auto drift = [] (double t) { return 1.0 + 0.004 * std::sin (twoPi * 0.75 * t) + 0.0012 * std::sin (twoPi * 6.3 * t + 1.0); };

    for (double note : { 0.0, 7.0, 12.0, 16.0 })
        for (int h : { 1, 2, 3, 5, 7 })
            addSine (s, note + h, 0.1 * (note - 8.0) / 8.0, [&] (double t) { return middleC * std::exp2 (note / 12.0) * h * drift (t); },
                     [&] (double t) { return std::pow (h, -1.7) * rise (t, 0.02) * (0.8 + 0.2 * std::sin (twoPi * 4.0 * t)) * rise (4.0 - t, 0.1); });

    add (s, noiseBand (4, 0.6, [] (double) { return 3500.0; }, [] (double t) { return 0.05 * rise (4.0 - t, 0.1); }, 31), 1.0f);
    add (s, drops (4, 25, 1200, 5000, 0.003, 33), 0.35f);
    return s;
}

Sound engine()
{
    Sound s (3);
    Random random (41);
    for (int h = 1; h < 90; ++h)
    {
        const double hz = middleC / 4.0 * h, speed = 9.0 + 3.0 * random.bipolar(), begin = random.unipolar();
        const double level = std::pow (h, -0.8) * (0.4 + 0.6 * std::abs (std::sin (h * 0.7))) / (1.0 + std::pow (hz / 3500.0, 4.0));
        const double pan = 0.5 * random.bipolar(), phase = twoPi * random.unipolar();
        addSine (s, phase, pan, [&] (double t) { return hz * (1.0 + 0.003 * std::sin (twoPi * 1.3 * t)); },
                 [&] (double t) { return level * (0.7 + 0.3 * std::sin (twoPi * (speed * t + begin))) * rise (t, 0.02) * rise (3.0 - t, 0.1); });
    }
    return s;
}

Sound make (int index)
{
    static constexpr Mode glass[] { { 1, 1, 3.2 }, { 2.32, 0.7, 2.4 }, { 4.25, 0.45, 1.6 }, { 6.63, 0.3, 1.0 }, { 9.38, 0.2, 0.7 }, { 12.2, 0.12, 0.4 } };
    static constexpr Mode wood[] { { 1, 1, 1.1 }, { 3.93, 0.45, 0.35 }, { 9.6, 0.2, 0.12 }, { 16.7, 0.1, 0.06 } };
    static constexpr Mode gong[] { { 0.5, 0.7, 7 }, { 0.503, 0.5, 6 }, { 1, 0.8, 6 }, { 1.34, 0.5, 5 }, { 1.71, 0.5, 4.5 }, { 2.03, 0.45, 4 }, { 2.49, 0.4, 3.6 }, { 2.98, 0.35, 3.2 },
                                   { 3.61, 0.3, 2.8 }, { 4.27, 0.25, 2.4 }, { 5.13, 0.22, 2 }, { 6.31, 0.18, 1.6 }, { 7.87, 0.14, 1.2 }, { 9.7, 0.1, 0.9 } };
    static constexpr Mode bowl[] { { 1, 1, 9 }, { 1.0045, 0.9, 9 }, { 2.71, 0.6, 6 }, { 2.722, 0.5, 6 }, { 5.06, 0.3, 3.5 }, { 5.08, 0.25, 3.5 }, { 7.95, 0.12, 2 } };
    static constexpr Mode tine[] { { 1, 1, 1.8 }, { 5.95, 0.22, 0.4 }, { 6.27, 0.12, 0.35 }, { 14.2, 0.06, 0.12 } };

    switch (index)
    {
        case 0:     return struck (3, glass, 0.3, 1);
        case 1:     return string (4, 0.00006, 1.0, 0.13, 4.5, 0.12, 0.12);
        case 2:     return string (4, 0.0003, 1.9, 0.12, 5.0, 0.30, 0.25);
        case 3:     return struck (1.5, wood, 0.9, 2);
        case 4:     return struck (5, gong, 0.2, 3);
        case 5:     return struck (5, bowl, 0.05, 4);
        case 6:     return string (2.5, 0.00002, 1.5, 0.21, 2.2, 0.45, 0.05);
        case 7:     return struck (2, tine, 0.7, 5);
        case 8:     return ensemble (4, 7, 16, 18, 0.25, [] (double hz, double t) { return sung (hz, 0.6 + 0.4 * std::sin (t)); }, 11);
        case 9:     return ensemble (4, 7, 11, 12, 0.18, [] (double hz, double) { return middleC / hz * (0.5 + bump (hz, 500, 220) + 0.8 * bump (hz, 1300, 500) + 0.6 * bump (hz, 2900, 900)); }, 12);
        case 10:    return ensemble (3, 2, 4, 1, 0.05, [] (double hz, double) { return std::pow (middleC / hz, 0.8) * (0.6 + bump (hz, 900, 500)) / (1.0 + std::pow (hz / 5000.0, 4.0)); }, 13);
        case 11:    return ensemble (3, 3, 5, 3, 0.09, [] (double hz, double t) { return std::pow (middleC / hz, 0.4) / (1.0 + std::pow (hz / (500.0 + 1700.0 * rise (t, 0.35)), 3.0)); }, 14);
        case 12:    return blownBottle();
        case 13:    return ensemble (4, 1, 0, 14, 0.04, [] (double hz, double t) { return sung (hz, t) * (0.65 + 0.35 * std::cos (twoPi * 2.0 * t)); }, 15);
        case 14:    return harmonicClimb();
        case 15:    return wornTape();
        case 16:    { auto s = drops (4, 420, 900, 9000, 0.012, 51); add (s, noiseBand (4, 0.5, [] (double) { return 5200.0; }, [] (double) { return 0.10; }, 53), 1.0f); return s; }
        case 17:    return noiseBand (5, 0.6, [] (double t) { return 500.0 + 2600.0 * std::pow (std::sin (pi * t / 5.0), 2.0); }, [] (double t) { return 0.15 + std::pow (std::sin (pi * t / 5.0), 3.0); }, 61);
        case 18:    return drops (4, 45, 2500, 14000, 0.05, 71);
        default:    return engine();
    }
}

/** Brings the loudest fifth of a second of every sound to one level, unless its peaks stand too tall. */
std::shared_ptr<const SampleBuffer> finish (Sound s)
{
    const auto window = (std::size_t) (0.2 * rate);
    double loudest = 0;
    float peak = 0;

    for (std::size_t start = 0; start + window <= s.size(); start += window / 4)
    {
        double sum = 0;
        for (std::size_t i = start; i < start + window; ++i) sum += (double) (s.left[i] * s.left[i] + s.right[i] * s.right[i]);
        loudest = std::max (loudest, sum / (2.0 * (double) window));
    }

    for (std::size_t i = 0; i < s.size(); ++i) peak = std::max ({ peak, std::abs (s.left[i]), std::abs (s.right[i]) });

    const auto gain = (float) std::min (0.25 / std::sqrt (loudest), 1.0 / (double) peak);
    for (auto* channel : { &s.left, &s.right }) for (float& x : *channel) x *= gain;
    return SampleBuffer::create (s.left, s.right, rate);
}
}

FactorySounds::FactorySounds()
{
    for (int i = 0; i < (int) names.size(); ++i) sounds.add ([i] { return finish (make (i)); });
}

const FactorySounds& FactorySounds::shared()
{
    static const FactorySounds instance;
    return instance;
}
}
