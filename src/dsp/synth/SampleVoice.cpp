#include "SampleVoice.h"

namespace daw::dsp
{
bool SampleVoice::Head::advance (double frames)
{
    position += frames;

    if (region.loop == SampleRegion::Loop::off)
        return position < (double) region.end;

    if (position >= (double) region.wrapPoint())
    {
        // At extreme speeds one step can cover several short loops.
        const auto start = (double) region.loopStart;
        position = start + std::fmod (position - start, (double) region.period());
        hasLooped = true;
    }

    return true;
}

void SampleVoice::start (const Note& newNote, const Controls& controls)
{
    note = newNote;
    reader.emplace (*note.buffer);
    head = { note.region, (double) note.region.begin, false };
    headFadeLeft = 0;
    hasLeftLoop = false;
    samplesPlayed = 0;
    fade.reset();
    glide.jumpTo (note.pitch);
    smoothed = controls.values;
    bend = note.bend;

    for (auto* envelope : { &amplitude, &filterShape, &pitchShape })
        envelope->reset();

    amplitude.start (controls.amplitude);
    filterShape.start (controls.filterShape);
    pitchShape.start (controls.pitchShape);

    for (std::size_t i = 0; i < lfos.size(); ++i)
        lfos[i].start (i + 1);

    // An edge that cuts into the sound needs a ramp. One that is silent already is left alone.
    const auto isLoudAt = [&] (std::int64_t position)
    {
        const auto frame = (std::int64_t) note.region.toSource ((double) position);
        return std::max (std::abs (note.buffer->channel (0)[frame]), std::abs (note.buffer->channel (1)[frame])) > 0.001f;
    };

    constexpr float shortestFadeOut = 0.002f;
    fadeInSamples = note.fadeInSeconds * controls.sampleRate;
    fadeOutSamples = (isLoudAt (note.region.end - 1) ? std::max (note.fadeOutSeconds, shortestFadeOut) : note.fadeOutSeconds)
                       * controls.sampleRate;

    now = computeTargets (controls);
    filter.start (controls.filter);
    stepLeft = 0;
    active = true;
}

void SampleVoice::kill()
{
    active = false;
    fade.reset();
    amplitude.reset();
}

void SampleVoice::glideTo (double pitch, double seconds, double sampleRate, float curve)
{
    glide.glideTo (pitch, std::llround (seconds * sampleRate), curve);
    stepLeft = 0;
}

void SampleVoice::release (bool leaveLoop, const Controls& controls)
{
    if (leaveLoop && head.region.loop != SampleRegion::Loop::off)
    {
        hasLeftLoop = true;
        setRegion (head.region, controls.sampleRate);
        return;
    }

    amplitude.release (controls.amplitude);
    filterShape.release (controls.filterShape);
}

void SampleVoice::setRegion (SampleRegion region, double sampleRate)
{
    region.begin = head.region.begin;

    if (hasLeftLoop)
    {
        region.loop = SampleRegion::Loop::off;
        region.crossfade = 0;
    }

    if (region == head.region)
        return;

    const double source = head.region.toSource (head.position);
    Head next { region, region.reverse ? (double) (region.numFrames - 1) - source : source, false };

    if (region.loop != SampleRegion::Loop::off && next.position >= (double) region.loopEnd)
    {
        next.position = (double) region.loopStart + std::fmod (next.position - (double) region.loopStart, (double) region.loopLength());
        next.hasLooped = true;
    }

    if (region.loop == SampleRegion::Loop::off && next.position >= (double) region.end)
    {
        fadeOut ((int) (0.003 * sampleRate));
        return;
    }

    // Changes that arrive during a crossfade start from the head that is coming in.
    previousHead = head;
    head = next;
    headFadeLeft = headFadeLength = std::max (1, (int) (0.005 * sampleRate));
}

float SampleVoice::level() const
{
    if (amplitude.isRising())
        return note.gain;

    return note.gain * (float) amplitude.level();
}

SampleVoice::Targets SampleVoice::computeTargets (const Controls& controls) const
{
    const auto lfoValue = [&] (std::size_t i) { return (double) lfos[i].value (controls.lfos[i]); };
    const auto lfoSum = [&] (Smoothed destination)
    {
        return smoothed[destination] * lfoValue (0) + smoothed[destination + 1] * lfoValue (1);
    };

    const double pitch = glide.value();
    const double semitones = pitch - note.root + note.tuning + smoothed[tuning] + bend + smoothed[pitchEnvelope] * pitchShape.level() + lfoSum (lfoPitch);

    Targets t;
    t.increment = note.buffer->sampleRate() / controls.sampleRate * controls.speed * std::exp2 (std::min (semitones, 72.0) / 12.0);
    t.increment = std::min (t.increment, 64.0);

    const double hzNote = smoothed[cutoff] + smoothed[keyTracking] * (pitch - 60.0) + smoothed[filterEnvelope] * filterShape.level() + lfoSum (lfoCutoff);
    t.cutoffHz = pitchToHz (std::clamp (hzNote, 0.0, 140.0));

    // Tremolo only turns down, so it can't push a loud sample into clipping.
    float volume = smoothed[gain] * note.gain;

    for (std::size_t i = 0; i < lfos.size(); ++i)
        volume *= 1.0f - smoothed[lfoVolume + i] * (float) (0.5 - 0.5 * lfoValue (i));

    const float position = std::clamp (smoothed[pan] + note.pan + (float) lfoSum (lfoPan), -1.0f, 1.0f);
    t.left = volume * std::min (1.0f, 1.0f - position);
    t.right = volume * std::min (1.0f, 1.0f + position);
    return t;
}

void SampleVoice::beginStep (const Controls& controls)
{
    stepLeft = glide.samplesLeft() > 0 ? (int) std::min<std::int64_t> (longestStep, glide.samplesLeft()) : longestStep;
    glide.advance (stepLeft);

    filterShape.advance (stepLeft, controls.filterShape);
    pitchShape.advance (stepLeft, controls.pitchShape);

    for (std::size_t i = 0; i < lfos.size(); ++i)
        lfos[i].advance (stepLeft, controls.lfos[i]);

    const float follow = std::min (1.0f, (float) (stepLeft / (0.01 * controls.sampleRate)));

    const auto approach = [=] (float& value, float goal)
    {
        const float distance = goal - value;
        value = std::abs (distance) < 1.0e-4f ? goal : value + distance * follow;
    };

    for (std::size_t i = 0; i < smoothed.size(); ++i)
        approach (smoothed[i], controls.values[i]);

    approach (bend, note.bend);

    target = computeTargets (controls);
    const float scale = 1.0f / (float) stepLeft;
    incrementStep = (target.increment - now.increment) / stepLeft;
    leftStep = (target.left - now.left) * scale;
    rightStep = (target.right - now.right) * scale;
    readSpeed = SampleReader::Speed::from (std::max (now.increment, target.increment));
    filter.update (controls.filter, target.cutoffHz, smoothed[resonance], stepLeft, controls.sampleRate);
}

/** The ramps at the two ends of the region. */
float SampleVoice::edgeGain (double framesPerSample) const
{
    double result = 1;

    if ((double) samplesPlayed < fadeInSamples)
        result = ((double) samplesPlayed + 1.0) / (fadeInSamples + 1.0);

    if (head.region.loop == SampleRegion::Loop::off)
        if (const double left = (double) head.region.end - head.position; left < fadeOutSamples * framesPerSample)
            result = std::min (result, left / (fadeOutSamples * framesPerSample));

    return (float) (result * result * (3.0 - 2.0 * result));
}

void SampleVoice::render (float* left, float* right, int numSamples, const Controls& controls)
{
    for (int i = 0; i < numSamples && active; ++i)
    {
        if (stepLeft == 0)
            beginStep (controls);

        const float envelope = (float) amplitude.next (controls.amplitude) * fade.next() * edgeGain (now.increment);

        if (amplitude.hasEnded (controls.amplitude) || fade.isFinished())
        {
            kill();
            return;
        }

        auto frame = reader->read (head.region, head.position, head.hasLooped, readSpeed);
        const bool stillPlaying = head.advance (now.increment);

        if (headFadeLeft > 0)
        {
            const auto old = reader->read (previousHead.region, previousHead.position, previousHead.hasLooped, readSpeed);
            const float share = (float) headFadeLeft / (float) (headFadeLength + 1);
            frame.left += (old.left - frame.left) * share;
            frame.right += (old.right - frame.right) * share;
            previousHead.advance (now.increment);
            --headFadeLeft;
        }

        if (filter.isRunning())
            filter.process (frame.left, frame.right);

        left[i] += frame.left * envelope * now.left;
        right[i] += frame.right * envelope * now.right;

        now.increment += incrementStep;
        now.left += leftStep;
        now.right += rightStep;
        ++samplesPlayed;

        if (--stepLeft == 0)
        {
            now = target;
            incrementStep = 0;
        }

        if (! stillPlaying)
        {
            kill();
            return;
        }
    }
}
}
