#include "dsp/devices/wavetable/SoundSource.h"

namespace daw::dsp::wavetable
{
using polysynth::Ramp;
using polysynth::StereoPiece;
using polysynth::VoiceBuffers;

namespace
{
/** Fades that keep a sound from clicking where it is cut: at its end, and at a start inside it. */
constexpr int edgeSamples = 192;

void addTo (VoiceBuffers& buffers, const SoundConfig& config, const StereoPiece& piece, int samples)
{
    for (std::size_t bus = 0; bus < buffers.buses.size(); ++bus)
        if (config.toBus[bus])
            for (int i = 0; i < samples; ++i)
            {
                buffers.buses[bus].left[i] += piece.left[i];
                buffers.buses[bus].right[i] += piece.right[i];
            }
}
}

void SampleOscillator::Head::setUp (const SoundConfig& c, UserSound::Ref sound)
{
    config = c;
    user = std::move (sound);
    hasLooped = false;
    position = 0;
    fadeIn = 0;
    isDone = config.buffer == nullptr || config.buffer->numFrames() == 0;
    if (isDone) return;

    const double length = std::abs (config.loopEnd - config.loopStart) * (double) config.buffer->numFrames();
    region = SampleRegion::make (*config.buffer, config.loop, config.isReversed, 0, 1, config.loopStart, config.loopEnd, config.loopFade * length);
}

/** A share of the sound in playing order. A place behind the loop would never come round to it. */
void SampleOscillator::Head::goTo (double share)
{
    if (isDone) return;
    const double last = region.loop == SampleRegion::Loop::off ? (double) region.end - 1.0 : (double) region.loopEnd - 1.0;
    position = std::clamp (share * (double) region.numFrames, 0.0, last);
    fadeIn = position > 0.0 ? edgeSamples : 0;
}

void SampleOscillator::start (const SoundConfig& config, UserSound::Ref user, float startShare)
{
    current.setUp (config, std::move (user));
    current.goTo ((double) startShare);
    fadeRemaining = 0;
}

void SampleOscillator::configure (const SoundConfig& config, const UserSound::Ref& user, int fadeSamples)
{
    if (fadeRemaining > 0 || config == current.config) return;

    // The new one goes on from the same place, wherever that is in its own order of playing.
    previous = current;
    current.setUp (config, user);

    if (! previous.isDone)
    {
        const double place = previous.region.toSource (previous.position) / (double) previous.region.numFrames;
        current.goTo (config.isReversed ? 1.0 - place : place);
        current.fadeIn = 0;
    }

    fadeRemaining = fadeLength = fadeSamples;
}

void SampleOscillator::setTarget (const SoundTarget& t, int samples, bool isFirst, bool hasArrived)
{
    if (isFirst)
    {
        speed = t.framesPerSample;
        left.jump (t.gainLeft);
        right.jump (t.gainRight);
    }
    else if (hasArrived)
    {
        speed = speedTarget;
    }

    speedTarget = t.framesPerSample;
    speedStep = (speedTarget - speed) / samples;
    readSpeed = SampleReader::Speed::from (std::max (speed, speedTarget));
    left.aim (t.gainLeft, samples, hasArrived);
    right.aim (t.gainRight, samples, hasArrived);
}

void SampleOscillator::renderHead (Head& h, VoiceBuffers& buffers, float share, float shareStep, int samples) const
{
    if (h.isDone || ! h.config.isOn) return;

    const SampleReader reader (*h.config.buffer);
    const auto& region = h.region;
    const bool loops = region.loop != SampleRegion::Loop::off;
    StereoPiece piece;
    piece.clear();

    for (int i = 0; i < samples && ! h.isDone; ++i)
    {
        const double now = speed + speedStep * i;
        float level = share + shareStep * (float) i;
        if (! loops) level *= std::min (1.0f, (float) (((double) region.end - h.position) / (now * edgeSamples)));
        if (h.fadeIn > 0) level *= 1.0f - (float) h.fadeIn-- / (float) edgeSamples;

        const auto frame = reader.read (region, h.position, h.hasLooped, readSpeed);
        piece.left[i] = frame.left * level * (left.value + left.step * (float) i);
        piece.right[i] = frame.right * level * (right.value + right.step * (float) i);
        h.position += now;

        if (loops && h.position >= (double) region.wrapPoint())
        {
            h.position = (double) region.loopStart + std::fmod (h.position - (double) region.loopStart, (double) region.period());
            h.hasLooped = true;
        }

        h.isDone = ! loops && h.position >= (double) region.end;
    }

    addTo (buffers, h.config, piece, samples);
}

void SampleOscillator::render (VoiceBuffers& buffers, int samples)
{
    const float faded = (float) fadeRemaining / (float) fadeLength, step = fadeRemaining > 0 ? 1.0f / (float) fadeLength : 0.0f;
    renderHead (current, buffers, 1.0f - faded, step, samples);

    if (fadeRemaining > 0)
    {
        renderHead (previous, buffers, faded, -step, samples);
        fadeRemaining = std::max (0, fadeRemaining - samples);
        if (fadeRemaining == 0) previous.user.reset();
    }

    speed += speedStep * samples;
    left.advance (samples);
    right.advance (samples);
}

void SampleOscillator::stop()
{
    for (auto* h : { &current, &previous })
    {
        h->user.reset();
        h->config = {};
        h->isDone = true;
    }
}

//==============================================================================
void GrainOscillator::prepare()
{
    (void) FixedSincTable<8>::shared();
    for (auto& c : clouds) c.grains.prepare (rate, maxGrains);
}

void GrainOscillator::start (const SoundConfig& config, UserSound::Ref user, std::uint64_t seed, double voiceRate)
{
    // The room stays the same, so this doesn't allocate again.
    if (rate != voiceRate)
        for (auto& cloud : clouds) cloud.grains.prepare (voiceRate, maxGrains);

    rate = voiceRate;
    randomSeed = seed;
    fadeRemaining = 0;
    wandered = 0;
    auto& c = clouds[current];
    c.config = config;
    c.user = std::move (user);
    c.grains.reset (seed);
}

void GrainOscillator::configure (const SoundConfig& config, const UserSound::Ref& user, int fadeSamples)
{
    if (fadeRemaining > 0 || config == clouds[current].config) return;

    current ^= 1;
    auto& c = clouds[current];
    c.config = config;
    c.user = user;
    c.grains.reset (++randomSeed);
    fadeRemaining = fadeLength = fadeSamples;
}

void GrainOscillator::setTarget (const GrainTarget& t, int samples, bool isFirst, bool hasArrived)
{
    target = t;

    if (isFirst)
    {
        left.jump (t.sound.gainLeft);
        right.jump (t.sound.gainRight);
        position.jump (t.position);
        return;
    }

    left.aim (t.sound.gainLeft, samples, hasArrived);
    right.aim (t.sound.gainRight, samples, hasArrived);
    position.aim (t.position, samples, hasArrived);
}

void GrainOscillator::renderCloud (Cloud& c, VoiceBuffers& buffers, float share, float shareStep, int samples)
{
    if (! c.config.isOn || c.config.buffer == nullptr || c.config.buffer->numFrames() == 0) return;

    const auto& t = target;
    const double frames = (double) c.config.buffer->numFrames(), pace = (double) t.scan * c.config.buffer->sampleRate() / rate;
    const float scatter = std::min (1.0f, t.scatterSeconds / 0.05f);

    GrainCloud<WrappedSound>::Settings s;
    s.position = (double) position.value * frames + wandered;
    s.advance = pace + (double) position.step * frames;
    s.lengthSeconds = (double) t.seconds;
    s.grainsPerSecond = std::min ((double) t.perSecond, 0.9 * maxGrains / (double) t.seconds);
    s.irregularity = 0.7f * scatter;
    s.spraySeconds = (double) t.scatterSeconds;
    s.speed = t.sound.framesPerSample;
    s.pitchSpread = t.pitchSpread;
    s.reverseShare = t.reverseShare;
    s.width = t.width;
    s.window = GrainWindow::make (t.shape, 0.0f);

    StereoPiece piece;
    piece.clear();
    c.grains.process (WrappedSound (*c.config.buffer), s, piece.left, piece.right, samples);

    for (int i = 0; i < samples; ++i)
    {
        const float level = share + shareStep * (float) i;
        piece.left[i] *= level * (left.value + left.step * (float) i);
        piece.right[i] *= level * (right.value + right.step * (float) i);
    }

    addTo (buffers, c.config, piece, samples);
}

void GrainOscillator::render (VoiceBuffers& buffers, int samples)
{
    const float faded = (float) fadeRemaining / (float) fadeLength, step = fadeRemaining > 0 ? 1.0f / (float) fadeLength : 0.0f;
    renderCloud (clouds[current], buffers, 1.0f - faded, step, samples);

    if (fadeRemaining > 0)
    {
        renderCloud (clouds[current ^ 1], buffers, faded, -step, samples);
        fadeRemaining = std::max (0, fadeRemaining - samples);
        if (fadeRemaining == 0) clouds[current ^ 1].user.reset();
    }

    // Kept within the sound, so that it stays exact however long a note is held.
    if (const auto* buffer = clouds[current].config.buffer; buffer != nullptr && buffer->numFrames() > 0)
        wandered = std::fmod (wandered + (double) target.scan * buffer->sampleRate() / rate * samples, (double) buffer->numFrames());

    left.advance (samples);
    right.advance (samples);
    position.advance (samples);
}

void GrainOscillator::stop()
{
    for (auto& c : clouds)
    {
        c.user.reset();
        c.config = {};
        c.grains.reset (1);
    }
}
}
