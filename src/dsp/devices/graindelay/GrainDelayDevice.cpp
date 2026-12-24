#include "dsp/devices/graindelay/GrainDelayDevice.h"
#include "dsp/control/TempoSync.h"
#include "dsp/devices/CommonParameters.h"
#include <utility>

namespace daw::dsp
{
namespace
{
constexpr float lowCutOff = 20, highCutOff = 20000;
constexpr double longestGrain = 1, longestScatter = 2;              // seconds

constexpr ParameterInfo table[]
{
    common::toggle ("sync", "Sync", true, "Sets the delay in note lengths instead of milliseconds."),
    { .id = "time", .name = "Time", .min = 5, .max = 4000, .defaultValue = 350, .unit = Unit::milliseconds, .scale = Scale::logarithmic, .description = "How far back grains are cut out when Sync is off." },
    { .id = "delayNote", .name = "Note", .max = (float) noteLengthNames.size() - 1, .defaultValue = (float) noteLengthIndex ("1/8D"), .choices = noteLengthNames, .description = "How far back grains are cut out when Sync is on. Never more than 4 seconds." },
    { .id = "feedback", .name = "Feedback", .max = 110, .defaultValue = 40, .unit = Unit::percent, .description = "How much of the grains is recorded again. Pitched grains climb or fall with every round, and above 100 they build up and saturate." },
    common::toggle ("freeze", "Freeze", false, "Holds the last seconds and plays grains around one moment of them, for as long as it is on."),
    { .id = "grainSize", .name = "Size", .min = 10, .max = 1000, .defaultValue = 150, .unit = Unit::milliseconds, .scale = Scale::logarithmic, .description = "Length of a grain. Short ones buzz and stutter, long ones flow into a cloud." },
    { .id = "grainRate", .name = "Density", .min = 1, .max = 100, .defaultValue = 20, .unit = Unit::hertz, .scale = Scale::logarithmic, .description = "Grains per second. Up to 64 sound at once." },
    { .id = "scatter", .name = "Scatter", .max = 2000, .defaultValue = 60, .unit = Unit::milliseconds, .description = "How much further back a grain may be cut out, and how uneven their beat is. At 0 the echoes keep their rhythm." },
    { .id = "pitch", .name = "Pitch", .min = -24, .max = 24, .unit = Unit::semitones, .description = "Shifts every grain. A higher one has to begin further back, by up to three times its length, so long high grains come later." },
    { .id = "pitchSpread", .name = "Pitch Spread", .max = 24, .unit = Unit::semitones, .description = "How far the pitch of each grain strays, up and down." },
    { .id = "backward", .name = "Reverse", .max = 100, .unit = Unit::percent, .description = "How many of the grains play backward." },
    { .id = "spread", .name = "Spread", .max = 100, .defaultValue = 60, .unit = Unit::percent, .description = "How far to the sides grains appear." },
    { .id = "shape", .name = "Shape", .max = 100, .defaultValue = 0, .unit = Unit::percent, .description = "From soft, bell-shaped grains to hard-edged ones." },
    { .id = "lowCut", .name = "Low Cut", .min = lowCutOff, .max = 2000, .defaultValue = 100, .unit = Unit::hertz, .scale = Scale::logarithmic, .description = "Thins out the grains, a little more on every round; off at 20 Hz." },
    { .id = "highCut", .name = "High Cut", .min = 500, .max = highCutOff, .defaultValue = 9000, .unit = Unit::hertz, .scale = Scale::logarithmic, .description = "Darkens the grains, a little more on every round; off at 20 kHz." },
    { .id = "mix", .name = "Mix", .max = 100, .defaultValue = 35, .unit = Unit::percent, .description = "Balance between the dry sound and the grains." },
    common::output, common::bypass
};

static_assert (std::size (table) == GrainDelayDevice::numParameters);

constexpr MeterInfo meterTable[]
{
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels }
};

/** The sound itself up to full scale and never more than twice that, so that no feedback runs away. */
float limited (float x)
{
    const float a = std::abs (x);
    return a <= 1.0f ? x : std::copysign (1.0f + std::tanh (a - 1.0f), x);
}

/** Turns what lies below a corner by a gain, and leaves the rest alone. */
Svf::Coefficients lowShelf (double hz, double gain, double sampleRate)
{
    auto c = Svf::Coefficients::design (hz, 0.7071, sampleRate);
    return c.mix (1.0, c.k * std::sqrt (gain), gain);
}
}

std::unique_ptr<Processor> GrainDelayDevice::create()                   { return std::make_unique<GrainDelayDevice>(); }
std::span<const ParameterInfo> GrainDelayDevice::parameters() const     { return table; }
std::span<const MeterInfo> GrainDelayDevice::meters() const             { return meterTable; }

GrainDelayDevice::GrainDelayDevice()
{
    for (std::size_t i = 0; i < numParameters; ++i) values[i] = table[i].defaultValue;
}

double GrainDelayDevice::delayFor (bool isSynced, double milliseconds, int noteIndex, double beatsPerMinute)
{
    if (! isSynced) return milliseconds * 0.001;

    // A note that doesn't fit is halved until it does, which is still in time.
    double seconds = noteLengthBeats (noteIndex) * samplesPerBeat (beatsPerMinute, 1.0);
    while (seconds > longestDelay) seconds *= 0.5;
    return seconds;
}

void GrainDelayDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;

    // Grains two octaves up have to start further back than their delay, by three times their length.
    recording.prepare ((int) ((longestDelay + longestScatter + 3 * longestGrain + 0.5) * sampleRate), EffectFrame::maxChunk);
    grains.prepare (sampleRate, maxGrains);
    started.prepare (maxGrains * framesPerGrain);
    filter.prepare (sampleRate);
    for (auto& d : dcBlockers) d.prepare (sampleRate);
    feedbackGain.prepare (sampleRate, 0.03);
    recordGain.prepare (sampleRate, 0.005);
    lowGain.prepare (sampleRate, 0.1);
    lowCorner.prepare (sampleRate, 0.1);
    frame.prepare (sampleRate, 0);
    reset();
}

void GrainDelayDevice::reset()
{
    for (std::size_t i = 0; i < numParameters; ++i) setParameter (i, values[i]);
    recording.reset();
    grains.reset (1);
    filter.reset();
    for (auto& d : dcBlockers) d.reset();
    feedbackGain.snap (feedbackGain.targetValue());
    recordGain.snap (recordGain.targetValue());
    for (auto& f : lows) f.reset();
    isCorrectionNew = true;
    for (auto& side : loop) side.fill (0.0f);
    loopPosition = 0;
    frame.reset();
}

void GrainDelayDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;

    switch ((Parameter) index)
    {
        case lowCut:                            filter.setLowCut (value, value > lowCutOff); break;
        case highCut:                           filter.setHighCut (value, value < highCutOff); break;
        case feedback:                          feedbackGain.setTarget (value * 0.01f); break;
        case freeze:                            recordGain.setTarget (value >= 0.5f ? 0.0f : 1.0f); break;
        case mix: case output: case bypass:     frame.setParameters (values[mix], values[output], values[bypass] >= 0.5f); break;
        default:                                break;
    }
}

void GrainDelayDevice::process (Block& block)
{
    tempo = block.transport.beatsPerMinute;
    frame.process (block, [this] (EffectFrame::Chunk& chunk) { processChunk (chunk); });
}

void GrainDelayDevice::processChunk (EffectFrame::Chunk& chunk)
{
    const int n = chunk.numSamples;

    // The recording ends softly when it is frozen, and begins softly when it goes on.
    const bool isFrozen = recordGain.targetValue() == 0.0f && ! recordGain.isMoving();

    for (int i = 0; i < n; ++i)
    {
        const float gain = feedbackGain.next();
        const auto place = (std::size_t) ((loopPosition + i) % loopDelay);
        if (isFrozen) continue;
        const float level = recordGain.next();
        recording.write (level * (chunk.audio[0][i] + gain * loop[0][place]), level * (chunk.audio[1][i] + gain * loop[1][place]));
    }

    const float scattered = values[scatter] * 0.001f;
    const double delay = delayFor (values[sync] >= 0.5f, (double) values[time], (int) values[note], tempo) * sampleRate;

    GrainCloud<LiveRecording>::Settings s;
    s.position = (double) recording.written() - (isFrozen ? 0 : n) - delay;
    s.advance = s.growth = isFrozen ? 0 : 1;
    s.lengthSeconds = (double) values[grainSize] * 0.001;
    s.grainsPerSecond = std::min ((double) values[grainRate], 0.9 * maxGrains / s.lengthSeconds);
    s.irregularity = 0.7f * std::min (1.0f, scattered / 0.05f);
    s.spraySeconds = (double) scattered;
    s.pitch = values[pitch];
    s.pitchSpread = values[pitchSpread];
    s.reverseShare = values[backward] * 0.01f;
    s.width = values[spread] * 0.01f;
    s.window = GrainWindow::make (values[shape] * 0.01f, 0.0f);

    for (auto* side : chunk.audio) std::fill_n (side, n, 0.0f);
    grains.process (recording, s, chunk.audio[0], chunk.audio[1], n);
    showGrains();

    // Scattered grains add up like noise, but waves much longer than the scatter still add up like one
    // sound. They get the level that is right for them, or the lows would build up in the loop.
    const float excess = 1.0f / GrainCloud<LiveRecording>::gainOfLikeSound (s);
    const float corner = std::clamp (0.7f / std::max (0.0007f, scattered), 10.0f, 1000.0f);
    lowGain.setTarget (excess);
    lowCorner.setTarget (corner);
    if (std::exchange (isCorrectionNew, false))
    {
        lowGain.snap (excess);
        lowCorner.snap (corner);
        lowCorrection = lowShelf ((double) corner, (double) excess, sampleRate);
    }

    for (int i = 0; i < n; ++i)
    {
        if (lowGain.isMoving() || lowCorner.isMoving())
        {
            const float gain = lowGain.next(), hz = lowCorner.next();
            lowCorrection = lowShelf ((double) hz, (double) gain, sampleRate);
        }

        for (std::size_t c = 0; c < 2; ++c) chunk.audio[c][i] = limited ((float) lows[c].process ((double) chunk.audio[c][i], lowCorrection));
        filter.process (chunk.audio[0][i], chunk.audio[1][i]);
        for (std::size_t c = 0; c < 2; ++c) loop[c][(std::size_t) loopPosition] = (float) dcBlockers[c].process ((double) chunk.audio[c][i]);
        loopPosition = (loopPosition + 1) % loopDelay;
    }
}

void GrainDelayDevice::showGrains()
{
    if (! started.isActive()) return;

    for (auto& g : grains.lastStarted())
    {
        const std::array<AudioTap::Frame, framesPerGrain> frames {{ { g.secondsBack, g.semitones }, { g.seconds, g.side }, { g.isReversed ? 1.0f : 0.0f, frame.inputDb() } }};
        started.write (frames);
    }
}

double GrainDelayDevice::tailSeconds() const
{
    if (values[freeze] >= 0.5f) return 30;
    const double round = delayFor (values[sync] >= 0.5f, (double) values[time], (int) values[note], tempo) + 0.001 * (double) (values[scatter] + values[grainSize]);
    const double kept = std::min (0.97, (double) values[feedback] * 0.01);
    return std::min (30.0, round * (1.0 + (kept > 0.001 ? std::log (0.001) / std::log (kept) : 0.0)));
}
}
