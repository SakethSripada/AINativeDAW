#include "dsp/devices/wavetable/SoundSource.h"

namespace daw::dsp::wavetable
{
using polysynth::Ramp;
using polysynth::StereoPiece;
using polysynth::VoiceBuffers;
using Loop = SampleRegion::Loop;

namespace
{
/** Fades that keep a sound from clicking where it is cut: at its end, and at a start inside it. */
constexpr int edgeSamples = 192;

/** A loop fades over at least this many frames, which also spares it the slow way around a hard join. */
constexpr double shortestLoop = 64, shortestLoopFade = 16;

/** Six octaves up, for which a sound has copies that don't fold back. */
constexpr double fastest = 64;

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
    isDone = ! config.canPlay();
    if (isDone) return;

    const double frames = (double) config.buffer->numFrames(), least = std::min (1.0, shortestLoop / frames);
    const double low = std::min ({ (double) config.loopStart, (double) config.loopEnd, 1.0 - least });
    const double high = std::max ({ (double) config.loopStart, (double) config.loopEnd, low + least });
    region = SampleRegion::make (*config.buffer, config.loop, config.isReversed, 0, 1, low, high,
                                 std::max (shortestLoopFade, (double) config.loopFade * (high - low) * frames));
}

/** A share of the sound in playing order. A place behind the loop would never come round to it. */
void SampleOscillator::Head::goTo (double share)
{
    if (isDone) return;
    const double last = region.loop == Loop::off ? (double) region.end - 1.0 : (double) region.loopEnd - 1.0;
    position = std::clamp (share * (double) region.numFrames, 0.0, last);
    fadeIn = position > 0.0 ? edgeSamples : 0;
}

/** From the place where the other one is, wherever that is in this one's own order of playing. */
void SampleOscillator::Head::goOnFrom (const Head& other)
{
    if (isDone) return;
    const bool isSameSound = config.buffer == other.config.buffer;

    // What has ended stays silent, unless it is a loop now.
    if (other.isDone)
    {
        isDone = isSameSound && region.loop == Loop::off;
        return;
    }

    if (isSameSound && region.loop == other.region.loop && region.reverse == other.region.reverse)
    {
        position = other.position;
        hasLooped = other.hasLooped;
        fadeIn = other.fadeIn;
        return;
    }

    const double frame = other.region.toSource (other.position) * (isSameSound ? 1.0 : (double) region.numFrames / (double) other.region.numFrames);
    goTo ((region.reverse ? (double) (region.numFrames - 1) - frame : frame) / (double) region.numFrames);
    fadeIn = 0;
}

void SampleOscillator::start (const SoundConfig& config, UserSound::Ref user, float startShare)
{
    current.setUp (config, std::move (user));
    current.goTo ((double) startShare);
    startAt = startShare;
    mustRestart = false;
    fadeRemaining = 0;
}

void SampleOscillator::configure (const SoundConfig& config, const UserSound::Ref& user, int fadeSamples)
{
    if (fadeRemaining > 0 || (config == current.config && ! mustRestart)) return;

    previous = current;
    current.setUp (config, user);

    if (mustRestart || ! previous.config.canPlay()) current.goTo ((double) startAt);
    else                                            current.goOnFrom (previous);

    mustRestart = false;
    fadeRemaining = fadeLength = fadeSamples;
}

void SampleOscillator::setTarget (const SoundTarget& t, int samples, bool isFirst, bool hasArrived)
{
    const double wanted = std::exp2 (t.semitones / 12.0);

    if (isFirst)
    {
        speed = wanted;
        left.jump (t.gainLeft);
        right.jump (t.gainRight);
    }
    else if (hasArrived)
    {
        speed = speedTarget;
    }

    speedTarget = wanted;
    speedStep = (speedTarget - speed) / samples;
    left.aim (t.gainLeft, samples, hasArrived);
    right.aim (t.gainRight, samples, hasArrived);

    for (auto* h : { &current, &previous })
    {
        h->baseSpeed = h->config.baseSpeed (t.tracking, t.voiceRate);
        h->readSpeed = SampleReader::Speed::from (std::min (fastest, h->baseSpeed * std::max (speed, speedTarget)));
    }
}

void SampleOscillator::renderHead (Head& h, VoiceBuffers& buffers, float share, float shareStep, int samples) const
{
    if (h.isDone) return;

    const SampleReader reader (*h.config.buffer);
    const auto& region = h.region;
    const bool loops = region.loop != Loop::off;
    StereoPiece piece;
    piece.clear();

    for (int i = 0; i < samples && ! h.isDone; ++i)
    {
        const double now = std::min (fastest, h.baseSpeed * (speed + speedStep * i));
        float level = share + shareStep * (float) i;
        if (! loops) level *= std::min (1.0f, (float) (((double) region.end - h.position) / (now * edgeSamples)));
        if (h.fadeIn > 0) level *= 1.0f - (float) h.fadeIn-- / (float) edgeSamples;

        // Where the direction turns the wave is unbroken, so reading straight on is clean enough there.
        const auto frame = region.loop == Loop::forward ? reader.read (region, h.position, h.hasLooped, h.readSpeed)
                                                        : reader.readSource (region.toSource (h.position), h.readSpeed);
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

    const auto& old = clouds[current];
    current ^= 1;
    auto& c = clouds[current];
    c.config = config;
    c.user = user;
    isSameCloud = config.canPlay() && old.config.canPlay() && config.buffer == old.config.buffer;

    // The same grains go on where only the way out has changed. Other ones need time to rise, so
    // the old ones make room for them slowly.
    if (isSameCloud) c.grains = old.grains;
    else             c.grains.reset (++randomSeed);

    const int gentle = config.canPlay() ? (int) (0.5 * std::min (0.5, (double) target.seconds) * rate) : 0;
    fadeRemaining = fadeLength = isSameCloud ? fadeSamples : std::max (fadeSamples, gentle);
}

void GrainOscillator::setTarget (const GrainTarget& t, int samples, bool isFirst, bool hasArrived)
{
    if (isFirst)
    {
        left.jump (t.sound.gainLeft);
        right.jump (t.sound.gainRight);
        position = (double) t.position;
    }
    else if (hasArrived)
    {
        position = (double) target.position;
    }

    target = t;
    positionStep = ((double) t.position - position) / samples;
    speed = std::exp2 (t.sound.semitones / 12.0);
    left.aim (t.sound.gainLeft, samples, hasArrived);
    right.aim (t.sound.gainRight, samples, hasArrived);
    for (auto& c : clouds) c.baseSpeed = c.config.baseSpeed (t.sound.tracking, rate);
}

void GrainOscillator::renderCloud (Cloud& c, VoiceBuffers& buffers, float share, float shareStep, int samples)
{
    if (! c.config.canPlay()) return;

    const auto& t = target;
    const double frames = (double) c.config.buffer->numFrames(), pace = (double) t.scan * c.config.buffer->sampleRate() / rate;
    const float scatter = std::min (1.0f, t.scatterSeconds / 0.05f);

    GrainCloud<BoundedSound>::Settings s;
    s.position = position * frames + wandered;
    if (wandered != 0.0) s.position -= std::floor (s.position / frames) * frames;       // the scan goes round and round
    s.advance = pace + positionStep * frames;
    s.speed = std::min (fastest, c.baseSpeed * speed);
    s.lengthSeconds = std::min ((double) t.seconds, frames / (s.speed * rate));
    s.grainsPerSecond = std::min ((double) t.perSecond, 0.9 * maxGrains / s.lengthSeconds);
    s.irregularity = 0.7f * scatter;
    s.spraySeconds = (double) t.scatterSeconds;
    s.pitchSpread = t.pitchSpread;
    s.reverseShare = t.reverseShare;
    s.width = t.width;
    s.window = GrainWindow::make (t.shape, 0.0f);

    StereoPiece piece;
    piece.clear();
    c.grains.process (BoundedSound (*c.config.buffer), s, piece.left, piece.right, samples);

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
    if (isSameCloud) renderCloud (clouds[current], buffers, 1.0f - faded, step, samples);
    else             renderCloud (clouds[current], buffers, 1.0f, 0.0f, samples);

    if (fadeRemaining > 0)
    {
        renderCloud (clouds[current ^ 1], buffers, faded, -step, samples);
        fadeRemaining = std::max (0, fadeRemaining - samples);
        if (fadeRemaining == 0) clouds[current ^ 1].user.reset();
    }

    if (const auto* buffer = clouds[current].config.buffer; buffer != nullptr && buffer->numFrames() > 0)
        wandered = std::fmod (wandered + (double) target.scan * buffer->sampleRate() / rate * samples, (double) buffer->numFrames());

    left.advance (samples);
    right.advance (samples);
    position += positionStep * samples;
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
