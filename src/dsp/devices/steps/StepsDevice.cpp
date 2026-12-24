#include "dsp/devices/steps/StepsDevice.h"
#include "dsp/control/TempoSync.h"
#include "dsp/devices/CommonParameters.h"
#include <utility>

namespace daw::dsp
{
using steps::Lane;

namespace
{
constexpr ParameterInfo depth (std::string_view id, std::string_view name, std::string_view text)
{
    return { .id = id, .name = name, .max = 100, .defaultValue = 100, .unit = Unit::percent, .description = text };
}

constexpr ParameterInfo table[]
{
    { .id = "rate", .name = "Rate", .max = (float) noteLengthNames.size() - 1, .defaultValue = (float) noteLengthIndex ("1/16"), .choices = noteLengthNames, .description = "Length of a step in the song's time." },
    { .id = "swing", .name = "Swing", .max = 100, .unit = Unit::percent, .description = "Delays every second step, at 100 by half a step." },
    { .id = "gate", .name = "Gate", .min = 5, .max = 100, .defaultValue = 100, .unit = Unit::percent, .description = "How much of each step is heard. At 100 there are no gaps." },
    { .id = "smoothing", .name = "Smoothing", .min = 1, .max = 200, .defaultValue = 5, .unit = Unit::milliseconds, .scale = Scale::logarithmic, .description = "How long volume, filter and pan take to reach the next step." },
    { .id = "fade", .name = "Fade", .min = 0.2f, .max = 50, .defaultValue = 5, .unit = Unit::milliseconds, .scale = Scale::logarithmic, .description = "Length of the crossfade where a repeat or a reversed step begins." },
    depth ("volumeDepth", "Volume Depth", "How strongly the volume row is applied."),
    depth ("filterDepth", "Filter Depth", "How strongly the filter row is applied. Below the middle it takes away highs, above it lows."),
    depth ("panDepth", "Pan Depth", "How far the pan row moves the sound."),
    depth ("pitchDepth", "Pitch Depth", "How far the pitch row shifts the sound."),
    { .id = "resonance", .name = "Resonance", .max = 100, .defaultValue = 15, .unit = Unit::percent, .description = "Emphasis at the filter's edge." },
    common::mix, common::output, common::bypass
};

static_assert (std::size (table) == StepsDevice::numParameters);

constexpr DataInfo texts[]
{
    { "volume", "Volume steps", DataInfo::Kind::pattern, "Up to 32 levels from 0 to 100 %, one for each step. A dot leaves a step as it is. Every row can have a length of its own.", "100 0 60 0" },
    { "filter", "Filter steps", DataInfo::Kind::pattern, "Up to 32 numbers from -100, which leaves only the lows, to 100, which leaves only the highs.", "-60 -30 . 40" },
    { "pan", "Pan steps", DataInfo::Kind::pattern, "Up to 32 places from -100, left, to 100, right.", "-80 80" },
    { "pitch", "Pitch steps", DataInfo::Kind::pattern, "Up to 32 shifts from -24 to 24 semitones.", ". . 12 -12" },
    { "repeat", "Repeat steps", DataInfo::Kind::pattern, "Up to 32 counts from 1 to 8: how often the beginning of the step is played within it.", ". . . 4" },
    { "reverse", "Reverse steps", DataInfo::Kind::pattern, "Up to 32 steps, 1 to play backward what came just before.", ". . . 1" }
};

static_assert (std::size (texts) == steps::numLanes);

constexpr double beatTolerance = 1.0e-7;            // hosts round, and a step must not begin a sample late for that
}

std::unique_ptr<Processor> StepsDevice::create()                { return std::make_unique<StepsDevice>(); }

StepsDevice::StepsDevice()
{
    for (std::size_t i = 0; i < numParameters; ++i) setParameter (i, table[i].defaultValue);
    for (std::size_t i = 0; i < steps::numLanes; ++i) setData (i, steps::parseLane ((Lane) i, {}).data);
}

std::span<const ParameterInfo> StepsDevice::parameters() const  { return table; }
std::span<const DataInfo> StepsDevice::data() const             { return texts; }

std::span<const MeterInfo> StepsDevice::meters() const
{
    static constexpr MeterInfo info[] { { "step", "Step", Unit::none }, { "inputLevel", "Input Level", Unit::decibels }, { "outputLevel", "Output Level", Unit::decibels } };
    return info;
}

void StepsDevice::setData (std::size_t index, std::shared_ptr<const PreparedData> data)
{
    handoffs[index].publish (std::static_pointer_cast<const steps::LaneSteps> (std::move (data)));
}

void StepsDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    history.prepare (sampleRate);
    shifter.prepare (sampleRate, 0.05);
    shifted.prepare (sampleRate, 0.004);
    frame.prepare (sampleRate, latency);
    for (auto& h : handoffs) h.update();
    reset();
}

void StepsDevice::reset()
{
    history.clear();
    heads.reset();
    shift = 0;
    shifter.setSemitones (0);
    shifter.reset();
    shifted.snap (0);
    late.fill ({});
    latePosition = 0;
    volume.snap (1);
    tone.snap (0);
    side.snap (0);
    for (auto* bank : { &lows, &highs }) for (auto& f : *bank) f.reset();
    shownResonance = -1;
    frame.setParameters (values[mix], values[output], values[bypass] >= 0.5f);
    frame.reset();
    wasPlaying = false;
    shownStep = 0;
}

StepsDevice::Step StepsDevice::stepAt (double beat) const
{
    // With swing, steps come in pairs of a long and a short one.
    const double pair = std::floor ((beat + beatTolerance) / (2.0 * stepBeats)), begin = pair * 2.0 * stepBeats;
    const double first = stepBeats * (1.0 + 0.005 * (double) values[swing]);
    const bool isSecond = beat + beatTolerance >= begin + first;

    Step s;
    s.index = 2 * (std::int64_t) pair + (isSecond ? 1 : 0);
    s.start = isSecond ? begin + first : begin;
    s.length = isSecond ? 2.0 * stepBeats - first : first;
    s.within = std::max (0.0, beat - s.start);
    return s;
}

/** Where in the song the sound for this moment comes from. */
timegate::ReadHeads::Target StepsDevice::placeFor (const Step& step, double beat, double beatsPerSample) const
{
    const double part = step.length / (double) laneAt (steps::repeat, step.index);
    const double round = std::floor ((step.within + beatTolerance) / part), into = std::max (0.0, step.within - round * part);
    const bool isBackward = laneAt (steps::reverse, step.index) > 0.5f;

    timegate::ReadHeads::Target target;
    target.source = { (double) step.index, (int) round, isBackward ? 1 : 0 };
    target.speed = isBackward ? -1.0 : 1.0;
    target.beat = isBackward ? step.start - into : step.start + into;
    if (! isBackward && round == 0.0) target.beat = beat;               // the song itself, without rounding
    target.nextBeat = target.beat + target.speed * beatsPerSample;
    return heads.aimed (target, history, (beat - target.beat) / beatsPerSample, values[fade] * 0.001 * sampleRate);
}

/** Heads for what the rows ask for, or for no change while the song stands still. */
void StepsDevice::setTargets (const Step* step)
{
    float level = 1, color = 0, place = 0, wantedShift = 0;

    if (step != nullptr)
    {
        const bool isOpen = values[gate] >= 100.0f || step->within < step->length * (double) values[gate] * 0.01;
        level = isOpen ? laneAt (steps::volume, step->index) * 0.01f : 0.0f;
        level = 1.0f + values[volumeDepth] * 0.01f * (level - 1.0f);
        color = laneAt (steps::filter, step->index) * values[filterDepth] * 0.0001f;
        place = laneAt (steps::pan, step->index) * values[panDepth] * 0.0001f;
        wantedShift = laneAt (steps::pitch, step->index) * values[pitchDepth] * 0.01f;
    }

    volume.setTarget (level);
    tone.setTarget (color);
    side.setTarget (place);

    if (wantedShift != 0.0f && wantedShift != shift)
    {
        shifter.setSemitones (shift = wantedShift);
        if (shifted.targetValue() == 0.0f) shifter.restart();
    }
    shifted.setTarget (wantedShift != 0.0f ? 1.0f : 0.0f);
    if (wantedShift == 0.0f && ! shifted.isMoving()) shift = 0;
}

/** Steps without a shift are the sound itself, as late as the shifter is at least. Coming from a shifted
    one there is no telling where in the sound the shifter is, so it isn't used for them. */
StereoFrame StepsDevice::transpose (StereoFrame x)
{
    const auto plain = std::exchange (late[(std::size_t) latePosition], x);
    latePosition = (latePosition + 1) % latency;
    const auto moved = shifter.process (x.left, x.right);
    const float share = shifted.next();
    return { plain.left + share * (moved.left - plain.left), plain.right + share * (moved.right - plain.right) };
}

StereoFrame StepsDevice::shape (StereoFrame x)
{
    const float color = tone.next(), level = volume.next(), place = side.next(), peak = values[resonance];

    if (color != shownTone || peak != shownResonance)
    {
        // From 20 kHz down to 100 Hz, and from 20 Hz up to 6 kHz.
        const double q = 0.7071 * std::pow (14.0, (double) peak * 0.01);
        lowPass = Svf::Coefficients::lowPass (20000.0 * std::exp2 (7.6 * (double) std::min (0.0f, color)), q, sampleRate);
        highPass = Svf::Coefficients::highPass (20.0 * std::exp2 (8.2 * (double) std::max (0.0f, color)), q, sampleRate);
        shownTone = color;
        shownResonance = peak;
    }

    // Near the middle both filters fade out, so that a step at rest is the sound itself.
    const float share = std::min (1.0f, 20.0f * std::abs (color));
    std::array<float, 2> sides { x.left, x.right };

    for (std::size_t c = 0; c < 2; ++c)
    {
        const double low = lows[c].process ((double) sides[c], lowPass), high = highs[c].process ((double) sides[c], highPass);
        sides[c] += share * ((float) (color < 0.0f ? low : high) - sides[c]);
    }

    return { sides[0] * level * std::min (1.0f, 1.0f - place), sides[1] * level * std::min (1.0f, 1.0f + place) };
}

void StepsDevice::process (Block& block)
{
    for (auto& h : handoffs) h.update();
    frame.setParameters (values[mix], values[output], values[bypass] >= 0.5f);
    stepBeats = noteLengthBeats ((int) values[rate]);
    if (block.numSamples == 0) return;

    // A filter that jumps sheds what it holds as a chirp, so it never moves faster than this.
    constexpr double quickestFilter = 0.015;
    const double seconds = 0.001 * (double) values[smoothing];
    volume.setLength (sampleRate, seconds);
    side.setLength (sampleRate, seconds);
    tone.setLength (sampleRate, std::max (quickestFilter, seconds));

    const bool isPlaying = block.transport.isPlaying;
    const double beatsPerSample = 1.0 / samplesPerBeat (block.transport.beatsPerMinute, sampleRate);
    lastTempo = block.transport.beatsPerMinute;
    bool hasJumped = false, isFirst = isPlaying && ! wasPlaying;

    if (isPlaying)       hasJumped = history.moveTo (block.transport.beatPosition, beatsPerSample, block.numSamples);
    else if (wasPlaying) history.forgetSong();
    wasPlaying = isPlaying;

    std::int64_t playing = -1;

    frame.process (block, [&] (EffectFrame::Chunk& chunk)
    {
        for (int n = 0; n < chunk.numSamples; ++n)
        {
            history.push (chunk.audio[0][n], chunk.audio[1][n]);
            timegate::ReadHeads::Target target;
            auto entry = timegate::ReadHeads::Entry::fadeIn;
            double fadeLength = values[fade] * 0.001 * sampleRate;

            if (isPlaying)
            {
                const double beat = history.beat();
                const auto step = stepAt (beat);
                target = placeFor (step, beat, beatsPerSample);
                setTargets (&step);
                fadeLength = std::min (fadeLength, step.length / (double) laneAt (steps::repeat, step.index) / beatsPerSample);
                playing = step.index;

                // The first hit after the start keeps its attack and its level.
                if (hasJumped && target.isLive) entry = timegate::ReadHeads::Entry::atOnce;
                if (isFirst) for (auto* s : { &volume, &tone, &side }) s->snap (s->targetValue());
                hasJumped = isFirst = false;
            }
            else
            {
                setTargets (nullptr);
            }

            const auto heard = heads.next (history, target, entry, std::max (4, (int) fadeLength));
            const auto shaped = shape (transpose ({ heard.left, heard.right }));
            chunk.audio[0][n] = shaped.left;
            chunk.audio[1][n] = shaped.right;
        }
    });

    shownStep.store (isPlaying ? (float) ((playing % stepCycle + stepCycle) % stepCycle + 1) : 0.0f, std::memory_order_relaxed);
}

double StepsDevice::tailSeconds() const
{
    return 2.0 * stepBeats * samplesPerBeat (lastTempo, sampleRate) / sampleRate + 0.1;
}
}
