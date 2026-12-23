#pragma once

#include "base/Result.h"
#include "dsp/core/Handoff.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>

namespace daw
{
/** Plays one sound file at a time next to the project, to hear it before using it. Nothing it
    does touches the song. Message thread only, apart from what the sound card calls. */
class SoundPlayer final : private juce::AudioIODeviceCallback, private juce::AsyncUpdater
{
public:
    static constexpr double longest = 60;               // seconds of the file; previews of a whole mix stop there

    struct Request
    {
        juce::File file;
        juce::Range<double> part;                       // seconds of the file; empty for all of it
        double stretch = 1;                             // how many times longer it becomes
        double pitch = 0;                               // semitones

        // To start on a beat: the time one is heard, by the computer's clock, and the time between two.
        double beatAt = 0, beatLength = 0;              // milliseconds; no length means at once
    };

    /** A request made ready: read, stretched and at the sound card's sample rate. */
    struct Sound
    {
        juce::AudioBuffer<float> audio;                 // always stereo
        double from = 0, secondsPerSample = 0;          // where in the file, to show the position
        double beatAt = 0, beatLength = 0;
    };

    explicit SoundPlayer (juce::AudioDeviceManager&);
    ~SoundPlayer() override;

    /** Reads the file in the background and plays it instead of the one before. */
    void play (Request);
    void stop();
    void setGain (float decibels)                       { gain = juce::Decibels::decibelsToGain (decibels); }

    /** Seconds into the file that is heard, or nothing when nothing is. */
    std::optional<double> position() const              { const double p = shownPosition; return p >= 0 ? std::optional<double> (p) : std::nullopt; }

    /** From play until the sound ends, also while it is read or waits for a beat. */
    bool isPlaying() const                              { return isLoading || shownPosition != notPlaying; }

    std::function<void (juce::String)> onProblem;

    void finishLoading();                               // for tests

    //==============================================================================
    /** Any thread but the audio thread. Null in the result if it was told to stop. */
    static Result<std::shared_ptr<const Sound>> prepare (const Request&, double sampleRate, const std::function<bool()>& shouldStop = {});

    /** What the sound card calls, with the computer's clock in milliseconds. */
    void render (float* const* outputs, int numOutputs, int numSamples, double now);

private:
    using Exchange = dsp::Handoff<Sound>;
    struct Voice { Exchange::Ref sound; int position = 0, delay = 0, fade = 0; bool isStopping = false; };

    static constexpr double notPlaying = -2, waiting = -1;
    static constexpr int fadeLength = 256;              // samples, long enough not to click

    juce::AudioDeviceManager& device;
    std::atomic<double> sampleRate { 48000 }, outputDelay { 0 }, shownPosition { notPlaying };
    std::atomic<float> gain { 1.0f };
    bool isLoading = false;

    Exchange exchange;
    std::array<Voice, 4> voices;                        // audio thread; the last is the newest
    float usedGain = 1.0f;

    std::atomic<int> newest { 0 };                      // counts requests, so that older ones are dropped
    juce::CriticalSection lock;                         // of ready only
    std::optional<std::pair<int, Result<std::shared_ptr<const Sound>>>> ready;
    juce::ThreadPool worker { juce::ThreadPoolOptions().withNumberOfThreads (1).withThreadName ("Sound preview") };

    void start (Exchange::Ref, double now);
    void mix (Voice&, float* const* outputs, int numOutputs, int numSamples);
    void handleAsyncUpdate() override;
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* outputs, int numOutputs, int numSamples, const juce::AudioIODeviceCallbackContext&) override
    {
        render (outputs, numOutputs, numSamples, juce::Time::getMillisecondCounterHiRes());
    }

    void audioDeviceAboutToStart (juce::AudioIODevice* d) override
    {
        sampleRate = d->getCurrentSampleRate();
        outputDelay = d->getOutputLatencyInSamples() * 1000.0 / d->getCurrentSampleRate();
    }

    void audioDeviceStopped() override                                  { shownPosition = notPlaying; }
};
}
