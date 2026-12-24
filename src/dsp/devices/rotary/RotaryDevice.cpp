#include "dsp/devices/rotary/RotaryDevice.h"
#include "dsp/core/FastMath.h"
#include "dsp/core/Sine.h"

namespace daw::dsp
{
using namespace rotary;

namespace
{
constexpr double speedOfSound = 343.0, splitHz = 800.0, shadeHz = 2200.0;

struct Build
{
    double radius;                                              // meters from the axis to where the sound comes out
    double direction;
    double behind, shadow;                                      // what is left behind it when close, of all and of the treble
    std::size_t numPaths;                                       // the walls matter little to the lows
};

constexpr Build builds[] { { 0.19, 1.0, 0.18, 0.22, 3 }, { 0.15, -1.0, 0.42, 1.0, 2 } };

struct Path { double seconds, turns, level; };
constexpr Path paths[2][3]                                      // for each microphone
{
    { { 0.0, 0.0, 1.0 }, { 0.0029, 0.37, 0.62 }, { 0.0071, 0.71, 0.45 } },
    { { 0.0, 0.0, 1.0 }, { 0.0041, 0.61, 0.62 }, { 0.0057, 0.19, 0.45 } }
};
}

RotaryDevice::RotaryDevice()
{
    for (std::size_t i = 0; i < table.size(); ++i) setParameter (i, table[i].defaultValue);
}

void RotaryDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    frame.prepare (sampleRate, latency);
    for (auto& r : rotors) r.line.prepare ((int) (0.012 * sampleRate) + latency);
    splitShape = LinkwitzRiley::Coefficients::design (splitHz, sampleRate);
    darkening = std::tan (pi * shadeHz / sampleRate);
    blocker.prepare (sampleRate);
    filter.prepare (sampleRate);
    for (auto* s : { &push, &hornLevel, &drumLevel }) s->prepare (sampleRate, 0.03);
    for (auto* s : { &closeness, &microphones, &echoes }) s->prepare (sampleRate, 0.06);
    for (std::size_t i = 0; i < table.size(); ++i) setParameter (i, values[i]);
    reset();
}

void RotaryDevice::reset()
{
    frame.reset();
    isWheelUp = false;

    for (std::size_t i = 0; i < rotors.size(); ++i)
    {
        auto& r = rotors[i];
        r.turns = 0;
        r.speed = goalFor (i);
        r.line.reset();
        for (auto& s : r.shade) s.reset();
    }

    tube.reset();
    blocker.reset();
    split.reset();
    filter.reset();
    for (auto* s : { &push, &hornLevel, &drumLevel, &closeness, &microphones, &echoes }) s->snap (s->targetValue());
    placeMicrophones (microphones.targetValue());
}

void RotaryDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;

    // Within 5 % of the new speed after the time that was set.
    const auto shareFor = [this] (Parameter p) { return 1.0 - std::exp (-3.0 / (values[p] * sampleRate)); };

    switch ((Parameter) index)
    {
        case hornRise:  rotors[0].share = shareFor (hornRise); break;
        case drumRise:  rotors[1].share = shareFor (drumRise); break;
        case drive:     push.setTarget (value); break;
        case distance:  closeness.setTarget (1.0f - value * 0.01f); break;
        case width:     microphones.setTarget (value * 0.01f); break;
        case room:      echoes.setTarget (value * 0.01f); break;
        case highCut:   filter.setHighCut (value, value < highCutOff); break;

        case balance:
            hornLevel.setTarget (std::min (1.0f, 1.0f + value * 0.01f));
            drumLevel.setTarget (std::min (1.0f, 1.0f - value * 0.01f));
            break;

        case mix: case output: case bypass:
            frame.setParameters (values[mix], values[output], values[bypass] >= 0.5f);
            break;

        case speed: case wheel: case hornSlow: case hornFast: case drumSlow: case drumFast: case numParameters: break;
    }
}

double RotaryDevice::goalFor (std::size_t rotor) const
{
    auto chosen = (Speed) (int) values[speed];
    if (isWheelUp && values[wheel] >= 0.5f && chosen != Speed::brake) chosen = chosen == Speed::slow ? Speed::fast : Speed::slow;
    if (chosen == Speed::brake) return 0;
    const bool isFast = chosen == Speed::fast;
    return values[rotor == 0 ? (isFast ? hornFast : hornSlow) : (isFast ? drumFast : drumSlow)];
}

/** The microphones stand up to half a turn apart. */
void RotaryDevice::placeMicrophones (float widthNow)
{
    const double apart = 0.5 * (double) widthNow;

    for (auto& r : rotors)
        for (std::size_t side = 0; side < 2; ++side)
            for (std::size_t p = 0; p < numPaths; ++p)
            {
                const double angle = paths[side][p].turns - apart * ((double) side - 0.5);
                r.aim[side * numPaths + p] = { sineOfTurns (angle + 0.25), sineOfTurns (angle) };
            }
}

void RotaryDevice::processSample (float& left, float& right)
{
    // One amplifier feeds both, so the sound becomes mono before it is spread again. Drive keeps the
    // level of music rather than of its peaks.
    constexpr double usual = 0.18;
    const double gain = std::max (0.03, (double) fastDbToGain (push.next()) - 1.0), makeup = usual * std::tanh (gain) / std::tanh (gain * usual);
    const double loud = blocker.process (makeup * tube.process (0.5 * ((double) left + (double) right), gain, Drive::Curve::tube));
    const auto bands = split.process (loud, splitShape);
    rotors[0].line.push ((float) bands.high * hornLevel.next());
    rotors[1].line.push ((float) bands.low * drumLevel.next());

    const double close = closeness.next(), echo = echoes.next();
    std::array<double, 2> sum {};

    for (std::size_t i = 0; i < rotors.size(); ++i)
    {
        auto& r = rotors[i];
        const auto& b = builds[i];
        r.speed += (goalFor (i) - r.speed) * r.share;
        r.turns += b.direction * r.speed / sampleRate;
        r.turns -= std::floor (r.turns);
        const double cosine = sineOfTurns (r.turns + 0.25), sine = sineOfTurns (r.turns), reach = b.radius / speedOfSound * sampleRate;
        const double behind = std::lerp (1.0, b.behind, 0.35 + 0.65 * close), shadow = std::lerp (1.0, b.shadow, 0.5 + 0.5 * close);

        for (std::size_t side = 0; side < 2; ++side)
            for (std::size_t p = 0; p < b.numPaths; ++p)
            {
                const auto& [c, s] = r.aim[side * numPaths + p];
                const double facing = cosine * c - sine * s, toward = 0.5 + 0.5 * facing;
                const double late = latency + reach * (1.0 - facing) + paths[side][p].seconds * sampleRate;
                const double heard = std::lerp (behind, 1.0, toward) * paths[side][p].level * (double) r.line.read (late);

                if (p == 0) sum[side] += r.shade[side].process (heard, Shelf::Settings::make (1.0, std::lerp (shadow, 1.0, toward), darkening));
                else        sum[side] += echo * heard;
            }
    }

    // The walls add to the sound and what points away takes from it, and here both only change it.
    const double keep = 1.5 / std::sqrt (1.0 + 0.6 * echo * echo);
    left = (float) (sum[0] * keep);
    right = (float) (sum[1] * keep);
    filter.process (left, right);
}

void RotaryDevice::process (Block& block)
{
    auto event = block.events.begin();

    frame.process (block, [&] (EffectFrame::Chunk& chunk)
    {
        for (int n = 0; n < chunk.numSamples; ++n)
        {
            for (; event != block.events.end() && event->sampleOffset <= chunk.start + n; ++event)
                if (event->type == NoteEvent::Type::wheel) isWheelUp = event->value > (isWheelUp ? 0.45f : 0.55f);

            if (microphones.isMoving()) placeMicrophones (microphones.next());
            processSample (chunk.audio[0][n], chunk.audio[1][n]);
        }
    });

    for (; event != block.events.end(); ++event)
        if (event->type == NoteEvent::Type::wheel) isWheelUp = event->value > (isWheelUp ? 0.45f : 0.55f);

    for (std::size_t i = 0; i < rotors.size(); ++i)
    {
        shown[i].store ((float) rotors[i].turns, std::memory_order_relaxed);
        shown[2 + i].store ((float) rotors[i].speed, std::memory_order_relaxed);
    }
    shown[4].store (goalFor (0) == (double) values[hornFast] ? 1.0f : 0.0f, std::memory_order_relaxed);
}

std::span<const MeterInfo> RotaryDevice::meters() const
{
    static constexpr MeterInfo info[] { { "hornAngle", "Horn angle" }, { "drumAngle", "Drum angle" }, { "hornSpeed", "Horn speed", Unit::hertz },
                                        { "drumSpeed", "Drum speed", Unit::hertz }, { "isFast", "Fast" } };
    return info;
}

float RotaryDevice::meterValue (std::size_t index) const        { return shown[index].load (std::memory_order_relaxed); }
}
