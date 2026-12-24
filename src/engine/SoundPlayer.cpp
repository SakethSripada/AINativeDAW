#include "SoundPlayer.h"
#include "engine/EngineHost.h"

namespace daw
{
namespace
{
using Buffer = juce::AudioBuffer<float>;

/** Makes audio longer or higher with the stretcher that audio clips use. */
Buffer stretched (const Buffer& source, double sampleRate, double ratio, double pitch, const std::function<bool()>& shouldStop)
{
    constexpr int block = 512;
    te::TimeStretcher stretcher;
    stretcher.initialise (sampleRate, block, source.getNumChannels(), te::TimeStretcher::defaultMode, {}, false);
    stretcher.setSpeedAndPitch ((float) ratio, (float) pitch);

    // Half of the delay is in the source's time and half in the result's.
    const int late = juce::roundToInt (stretcher.getLatencySamples() * 0.5 * (1.0 + ratio)), length = juce::roundToInt (source.getNumSamples() * ratio);
    Buffer input (source.getNumChannels(), juce::roundToInt (block / ratio) + 1), output (source.getNumChannels(), length + late + block);
    output.clear();
    double sourcePosition = 0;
    int read = 0;

    for (int written = 0; written + block <= output.getNumSamples(); written += block)
    {
        if (shouldStop && shouldStop()) return {};

        // The source is read by its exact position, because a rounded count for every block would drift.
        sourcePosition += block / ratio;
        const int count = juce::roundToInt (sourcePosition) - read, available = juce::jlimit (0, count, source.getNumSamples() - read);
        input.clear();
        for (int c = 0; c < source.getNumChannels() && available > 0; ++c) input.copyFrom (c, 0, source, c, read, available);
        read += count;

        std::array<float*, 2> to { output.getWritePointer (0, written), output.getWritePointer (output.getNumChannels() - 1, written) };
        stretcher.processData (input.getArrayOfReadPointers(), count, to.data());
    }

    Buffer result (source.getNumChannels(), length);
    for (int c = 0; c < result.getNumChannels(); ++c) result.copyFrom (c, 0, output, c, late, length);
    return result;
}

Buffer resampled (const Buffer& source, double ratio)
{
    // The interpolator is late by some samples of the source, which are fed as silence after its end.
    const int late = juce::roundToInt (juce::Interpolators::WindowedSinc::getBaseLatency() / ratio), length = juce::roundToInt (source.getNumSamples() / ratio);
    Buffer input (1, source.getNumSamples() + juce::roundToInt ((late + 2) * ratio) + 2 * (int) juce::Interpolators::WindowedSinc::getBaseLatency()), output (1, length + late), result (source.getNumChannels(), length);

    for (int c = 0; c < source.getNumChannels(); ++c)
    {
        input.clear();
        input.copyFrom (0, 0, source, c, 0, source.getNumSamples());
        juce::Interpolators::WindowedSinc interpolator;
        interpolator.process (ratio, input.getReadPointer (0), output.getWritePointer (0), output.getNumSamples());
        result.copyFrom (c, 0, output, 0, late, length);
    }

    return result;
}
}

Result<std::shared_ptr<const SoundPlayer::Sound>> SoundPlayer::prepare (const Request& r, double rate, const std::function<bool()>& shouldStop)
{
    const auto name = "'" + r.file.getFileName().toStdString() + "'";
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (r.file));
    if (reader == nullptr || reader->sampleRate <= 0 || reader->lengthInSamples <= 0 || reader->numChannels == 0) return Error { name + " can't be played" };

    const double seconds = (double) reader->lengthInSamples / reader->sampleRate;
    const auto part = r.part.isEmpty() ? juce::Range<double> (0, seconds) : r.part.getIntersectionWith ({ 0, seconds });
    const int length = (int) (juce::jmin (longest, part.getLength()) * reader->sampleRate);
    if (length <= 0) return Error { name + " has nothing to play there" };

    Buffer audio (2, length);
    if (! reader->read (&audio, 0, length, (juce::int64) (part.getStart() * reader->sampleRate), true, true)) return Error { name + " can't be read" };
    if (shouldStop && shouldStop()) return std::shared_ptr<const Sound>();

    const double ratio = juce::jlimit (0.25, 4.0, r.stretch);
    if (std::abs (ratio - 1.0) > 0.001 || std::abs (r.pitch) > 0.01) audio = stretched (audio, reader->sampleRate, ratio, r.pitch, shouldStop);
    if (shouldStop && shouldStop()) return std::shared_ptr<const Sound>();
    if (reader->sampleRate != rate) audio = resampled (audio, reader->sampleRate / rate);

    auto sound = std::make_shared<Sound>();
    sound->audio = std::move (audio);
    sound->from = part.getStart();
    sound->secondsPerSample = 1.0 / (rate * ratio);
    sound->beatAt = r.beatAt;
    sound->beatLength = r.beatLength;
    sound->numReady = sound->audio.getNumSamples();
    return std::shared_ptr<const Sound> (std::move (sound));
}

//==============================================================================
SoundPlayer::SoundPlayer (juce::AudioDeviceManager& d) : device (d)
{
    device.addAudioCallback (this);
}

SoundPlayer::~SoundPlayer()
{
    ++newest;                                           // makes the worker stop early
    worker.removeAllJobs (true, -1);
    cancelPendingUpdate();
    device.removeAudioCallback (this);
}

void SoundPlayer::play (Request request)
{
    isLoading = true;

    worker.addJob ([this, request = std::move (request), number = ++newest]
    {
        const auto isOld = [&] { return newest != number; };
        if (isOld()) return;
        if (request.maker) return make (request, number);
        auto sound = prepare (request, sampleRate, isOld);
        if (! isOld()) give (number, std::move (sound));
    });
}

void SoundPlayer::give (int number, Result<std::shared_ptr<const Sound>> sound)
{
    const juce::ScopedLock hold (lock);
    ready.emplace (number, std::move (sound));
    triggerAsyncUpdate();
}

/** Gives the sound away as soon as its beginning is there, and goes on filling it. The sound card never reads
    past numReady, and what is before that doesn't change any more. */
void SoundPlayer::make (const Request& r, int number)
{
    const double rate = sampleRate, ratio = r.maker->sampleRate / rate;
    const auto sound = std::make_shared<Sound>();
    sound->audio.setSize (2, juce::roundToInt (juce::jmin (longest, r.maker->seconds) * rate));
    sound->secondsPerSample = 1.0 / rate;
    sound->beatAt = r.beatAt;
    sound->beatLength = r.beatLength;
    const int length = sound->audio.getNumSamples(), enough = juce::jmin (length, juce::roundToInt (headStart * rate));

    // At another rate than the sound card's, the pieces go through a resampler that remembers where it was.
    std::array<juce::Interpolators::WindowedSinc, 2> resamplers;
    std::array<std::vector<float>, 2> waiting;
    int written = 0;
    bool isGiven = false;

    const auto status = r.maker->make ([&] (const float* left, const float* right, int count)
    {
        if (newest != number) return false;
        int made = juce::jmin (count, length - written);

        if (std::abs (ratio - 1.0) < 1.0e-6)
        {
            sound->audio.copyFrom (0, written, left, made);
            sound->audio.copyFrom (1, written, right, made);
        }
        else
        {
            waiting[0].insert (waiting[0].end(), left, left + count);
            waiting[1].insert (waiting[1].end(), right, right + count);
            made = juce::jlimit (0, length - written, (int) ((double) waiting[0].size() / ratio) - 2);

            for (int c = 0; c < 2; ++c)
            {
                auto& input = waiting[(std::size_t) c];
                const int used = made > 0 ? resamplers[(std::size_t) c].process (ratio, input.data(), sound->audio.getWritePointer (c, written), made) : 0;
                input.erase (input.begin(), input.begin() + juce::jmin (used, (int) input.size()));
            }
        }

        written += made;
        sound->numReady.store (written, std::memory_order_release);
        if (written >= enough && ! std::exchange (isGiven, true)) give (number, std::shared_ptr<const Sound> (sound));
        return written < length;
    });

    if (newest != number) return;
    if (! status) return give (number, status.error());

    // What was announced and never came is silent.
    for (int c = 0; c < 2; ++c) sound->audio.clear (c, written, length - written);
    sound->numReady.store (length, std::memory_order_release);
    if (! isGiven) give (number, std::shared_ptr<const Sound> (sound));
}

void SoundPlayer::stop()
{
    ++newest;
    isLoading = false;
    exchange.publish (nullptr);
}

void SoundPlayer::handleAsyncUpdate()
{
    std::optional<std::pair<int, Result<std::shared_ptr<const Sound>>>> next;

    {
        const juce::ScopedLock hold (lock);
        next = std::exchange (ready, std::nullopt);
    }

    if (! next || next->first != newest) return;
    isLoading = false;

    if (next->second)        exchange.publish (*next->second);
    else if (onProblem)      onProblem (juce::String (juce::CharPointer_UTF8 (next->second.error().message.c_str())));
}

void SoundPlayer::finishLoading()
{
    while (worker.getNumJobs() > 0) juce::Thread::sleep (1);
    handleAsyncUpdate();
}

//==============================================================================
void SoundPlayer::start (Exchange::Ref sound, double now)
{
    for (auto& v : voices) v.isStopping = true;
    std::rotate (voices.begin(), voices.begin() + 1, voices.end());
    voices.back() = {};
    if (! sound) return;

    double wait = 0;
    if (sound->beatLength > 0)
    {
        // Reading may have taken longer than the beat that was meant, so it waits for the first one to come.
        wait = std::fmod (sound->beatAt - outputDelay - now, sound->beatLength);
        if (wait < 0) wait += sound->beatLength;
    }

    voices.back().delay = (int) (wait * 0.001 * sampleRate);
    voices.back().sound = std::move (sound);
}

void SoundPlayer::mix (Voice& v, float* const* outputs, int numOutputs, int numSamples)
{
    if (v.isStopping && v.position == 0) { v.sound.reset(); return; }       // it was never heard
    const int skipped = juce::jmin (v.delay, numSamples);
    v.delay -= skipped;

    const auto& audio = v.sound->audio;
    const int count = juce::jmin (numSamples - skipped, v.sound->numReady.load (std::memory_order_acquire) - v.position);

    for (int i = 0; i < count; ++i)
    {
        if (v.isStopping && ++v.fade > fadeLength) { v.sound.reset(); return; }
        const float level = v.isStopping ? 1.0f - (float) v.fade / fadeLength : 1.0f;
        for (int c = 0; c < juce::jmin (2, numOutputs); ++c)
            if (outputs[c] != nullptr) outputs[c][skipped + i] += level * audio.getSample (c, v.position + i);
    }

    v.position += count;
    const bool hasRunDry = v.isStopping && count < numSamples - skipped;       // no more of it may ever be made
    if (hasRunDry || v.position >= audio.getNumSamples()) v.sound.reset();
}

void SoundPlayer::render (float* const* outputs, int numOutputs, int numSamples, double now)
{
    for (int c = 0; c < numOutputs; ++c) if (outputs[c] != nullptr) juce::FloatVectorOperations::clear (outputs[c], numSamples);
    if (exchange.update()) start (exchange.latest(), now);
    for (auto& v : voices) if (v.sound) mix (v, outputs, numOutputs, numSamples);

    const float wanted = gain, step = (wanted - usedGain) / (float) juce::jmax (1, numSamples);
    for (int c = 0; c < juce::jmin (2, numOutputs); ++c)
        if (outputs[c] != nullptr)
            for (int i = 0; i < numSamples; ++i) outputs[c][i] *= usedGain + step * (float) (i + 1);
    usedGain = wanted;

    const auto& heard = voices.back();
    shownPosition = ! heard.sound ? notPlaying : heard.delay > 0 || heard.position == 0 ? waiting : heard.sound->from + heard.position * heard.sound->secondsPerSample;
}
}
