#include "ConvolutionDevice.h"
#include "dsp/core/FastMath.h"

namespace daw::dsp
{
namespace
{
constexpr double longestPredelaySeconds = 2.0;
constexpr double lowShelfHz = 250, highShelfHz = 4000;
constexpr double deepestDriftSeconds = 0.0025;

/** As in the other reverb: two unrelated sides lose a little less in mono this way. */
constexpr float normalSide = 0.9f;

/** Offline, how often a response that is being moved is worked out again. */
constexpr int lookEvery = 8192;

struct OwnImpulse final : PreparedData { ImpulsePtr impulse; };

constexpr DataInfo texts[]
{
    { "file", "Impulse file", DataInfo::Kind::file,
      "An audio file with the response of a space, as its path: mono, stereo, or four channels for true stereo (left to left, left to right, right to left, right to right). Empty plays the built-in space.", {} }
};

constexpr MeterInfo meterTable[]
{
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels }
};
}

ConvolutionDevice::ConvolutionDevice (ImpulseAudio::Reader reader)
    : readFile (reader), builder (convolver, [shaper = std::make_shared<ImpulseShaper>()] (const KernelBuilder::Wish& w, const ImpulsePtr& own, double rate)
      {
          return shaper->shape (own != nullptr ? own : SpaceLibrary::shared().space ((int) w[0]), { w[1], w[2], w[3], w[4], w[5], w[6], w[7] > 0.5f, w[8] > 0.5f }, rate);
      })
{
    for (auto& w : drifting.wander) w.reset (1);
    for (std::size_t i = 0; i < values.size(); ++i)
        setParameter (i, Parameters::table[i].defaultValue);
}

std::unique_ptr<Processor> ConvolutionDevice::create()              { return std::make_unique<ConvolutionDevice>(); }
std::span<const DataInfo> ConvolutionDevice::data() const           { return texts; }
std::span<const MeterInfo> ConvolutionDevice::meters() const        { return meterTable; }

DataResult ConvolutionDevice::prepareData (std::size_t, std::string_view text) const
{
    auto result = std::make_shared<OwnImpulse>();
    if (text.empty()) return { result };
    if (readFile == nullptr) return { nullptr, "files can't be read here" };

    std::string error;
    const auto audio = readFile (std::string (text), error);
    if (error.empty()) result->impulse = impulseFromAudio (audio, error);
    if (result->impulse == nullptr) return { nullptr, std::move (error) };
    return { result };
}

void ConvolutionDevice::setData (std::size_t, std::shared_ptr<const PreparedData> data)
{
    builder.setOwn (static_cast<const OwnImpulse&> (*data).impulse);
}

void ConvolutionDevice::wantKernel()
{
    using P = Parameters;
    builder.want ({ values[P::space], values[P::size] * 0.01f, values[P::decay] * 0.01f, values[P::lowDecay], values[P::highDecay], values[P::attack] * 0.001f,
                    values[P::length] * 0.01f, values[P::reverse], values[P::trueStereo] });
}

void ConvolutionDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    isOffline = setup.isOffline;

    for (auto& line : predelayLines)
        line.prepare ((int) (longestPredelaySeconds * sampleRate));

    predelayTime.prepare (sampleRate, 0.03);
    cuts.prepare (sampleRate);
    convolver.prepare ((int) (ImpulseShaper::longestSeconds * sampleRate));
    builder.prepare (sampleRate, isOffline);

    width.prepare (sampleRate, 0.03);
    lowDb.prepare (sampleRate, 0.1);
    highDb.prepare (sampleRate, 0.1);

    for (auto& line : drifting.lines)
        line.prepare ((int) (4 * deepestDriftSeconds * sampleRate) + 2 * SincDelayLine::maxRun);

    drifting.amount.prepare (sampleRate, 0.03);
    drifting.depth.prepare (sampleRate / driftStep, 0.2);
    ducker.prepare (sampleRate);
    frame.prepare (sampleRate, 0);
    reset();
}

void ConvolutionDevice::reset()
{
    if (isOffline) builder.buildNow();
    convolver.reset();
    untilLook = 0;

    for (auto& line : predelayLines)
        line.reset();

    cuts.reset();
    for (auto* shelves : { &lowShelves, &highShelves })
        for (auto& s : *shelves) s.reset();

    for (auto* s : { &lowDb, &highDb, &width, &drifting.amount, &drifting.depth })
        s->snap (s->targetValue());

    updateShelves (lowDb.targetValue(), highDb.targetValue());

    for (std::size_t c = 0; c < 2; ++c)
    {
        drifting.lines[c].reset();
        drifting.wander[c].reset ((std::uint32_t) c + 11);
    }

    drifting.untilNext = 0;
    drifting.now.fill (0);
    drifting.target.fill (0);
    ducker.reset();
    frame.reset();
    jumpToPredelay = true;
}

void ConvolutionDevice::setParameter (std::size_t index, float value)
{
    using P = Parameters;
    values[index] = value;

    switch ((P::Index) index)
    {
        case P::space: case P::size: case P::decay: case P::lowDecay: case P::highDecay: case P::attack: case P::length: case P::reverse: case P::trueStereo:
            wantKernel();
            break;

        case P::lowCut:         cuts.setLowCut (value, value > P::lowCutOff); break;
        case P::highCut:        cuts.setHighCut (value, value < P::highCutOff); break;
        case P::lowGain:        lowDb.setTarget (value); break;
        case P::highGain:       highDb.setTarget (value); break;
        case P::width:          width.setTarget (value * 0.01f * normalSide); break;
        case P::duck:           ducker.setDepthDb (value); break;
        case P::duckRelease:    ducker.setReleaseMilliseconds (value); break;

        case P::modulationRate: case P::modulationDepth:
            // The same depth bends the pitch more the faster it moves, so faster is shallower.
            drifting.amount.setTarget (values[P::modulationDepth] > 0 ? 1.0f : 0.0f);
            drifting.depth.setTarget (values[P::modulationDepth] * 0.01f * std::min (1.0f, 0.5f / std::max (0.05f, values[P::modulationRate])));
            break;

        case P::mix: case P::output: case P::bypass:
            frame.setParameters (values[P::mix], values[P::output], isOn (P::bypass));
            break;

        default:
            break;
    }
}

double ConvolutionDevice::predelaySamples (double beatsPerMinute) const
{
    double samples = isOn (Parameters::predelaySync) ? noteLengthBeats ((int) values[Parameters::predelayNote]) * samplesPerBeat (beatsPerMinute, sampleRate)
                                                     : values[Parameters::predelay] * 0.001 * sampleRate;

    while (samples > longestPredelaySeconds * sampleRate)
        samples *= 0.5;

    return std::round (samples);
}

void ConvolutionDevice::updateShelves (float low, float high)
{
    lowShelf = Shelf::Settings::make (fastDbToGain (low), 1, fastTanPi (std::min (0.45, lowShelfHz / sampleRate)));
    highShelf = Shelf::Settings::make (1, fastDbToGain (high), fastTanPi (std::min (0.45, highShelfHz / sampleRate)));
}

void ConvolutionDevice::process (Block& block)
{
    lastTempo = block.transport.beatsPerMinute;

    if (std::exchange (jumpToPredelay, false)) predelayTime.snap (predelaySamples (lastTempo));
    else                                       predelayTime.setTarget (predelaySamples (lastTempo));

    frame.process (block, [this] (const EffectFrame::Chunk& chunk) { processChunk (chunk); });
}

void ConvolutionDevice::processChunk (const EffectFrame::Chunk& chunk)
{
    float *left = chunk.audio[0], *right = chunk.audio[1];
    const int count = chunk.numSamples;

    delayAndCut (left, right, count);
    convolve (left, right, count);

    for (int n = 0; n < count; ++n)
    {
        if (lowDb.isMoving() || highDb.isMoving()) updateShelves (lowDb.next(), highDb.next());
        left[n] = (float) highShelves[0].process (lowShelves[0].process (left[n], lowShelf), highShelf);
        right[n] = (float) highShelves[1].process (lowShelves[1].process (right[n], lowShelf), highShelf);
    }

    drift (left, right, count);

    for (int n = 0; n < count; ++n)
    {
        const float gain = ducker.next (chunk.dry[0][n], chunk.dry[1][n]);
        const float mid = 0.5f * (left[n] + right[n]) * gain, side = 0.5f * (left[n] - right[n]) * width.next() * gain;
        left[n] = mid + side;
        right[n] = mid - side;
    }
}

void ConvolutionDevice::delayAndCut (float* left, float* right, int numSamples)
{
    for (int n = 0; n < numSamples; ++n)
    {
        predelayLines[0].push (left[n]);
        predelayLines[1].push (right[n]);

        const auto taps = predelayTime.next();              // always whole samples
        const auto read = [&] (const SincDelayLine& line)
        {
            return taps.currentGain * line.read ((int) taps.current) + taps.nextGain * line.read ((int) taps.next);
        };

        left[n] = read (predelayLines[0]);
        right[n] = read (predelayLines[1]);
        cuts.process (left[n], right[n]);
    }
}

void ConvolutionDevice::convolve (float* left, float* right, int numSamples)
{
    if (! isOffline) return convolver.process (left, right, numSamples);

    // An export has the time to wait for each response, so it always sounds the same.
    for (int done = 0; done < numSamples;)
    {
        if (untilLook == 0)
        {
            builder.buildNow();
            untilLook = lookEvery;
        }

        const int count = std::min (untilLook, numSamples - done);
        convolver.process (left + done, right + done, count);
        untilLook -= count;
        done += count;
    }
}

void ConvolutionDevice::drift (float* left, float* right, int numSamples)
{
    auto& d = drifting;
    const std::array<float*, 2> audio { left, right };
    const bool isNeeded = d.amount.isMoving() || d.amount.targetValue() > 0;

    for (int n = 0; n < numSamples; ++n)
    {
        for (std::size_t c = 0; c < 2; ++c) d.lines[c].push (audio[c][n]);

        if (d.untilNext == 0)
        {
            d.untilNext = driftStep;
            const float depth = d.depth.next() * (float) (deepestDriftSeconds * sampleRate);
            for (std::size_t c = 0; c < 2; ++c)
            {
                const float place = d.wander[c].advance ((float) (driftStep * 2 * values[Parameters::modulationRate] / sampleRate));
                d.now[c] = d.target[c];
                d.target[c] = depth * (1 + place);
                d.step[c] = (d.target[c] - d.now[c]) / driftStep;
            }
        }

        --d.untilNext;

        for (std::size_t c = 0; c < 2; ++c) d.now[c] += d.step[c];

        if (isNeeded)
        {
            const float amount = d.amount.next();
            for (std::size_t c = 0; c < 2; ++c) audio[c][n] += amount * (d.lines[c].readNear (1.0 + d.now[c]) - audio[c][n]);
        }
    }
}

double ConvolutionDevice::tailSeconds() const
{
    return predelaySamples (lastTempo) / sampleRate + builder.length() + 4 * deepestDriftSeconds;
}
}
