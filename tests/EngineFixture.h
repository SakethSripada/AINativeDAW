#pragma once

#include "devices/DevicePlugin.h"
#include "engine/EngineHost.h"
#include "model/Project.h"
#include <catch2/catch_test_macros.hpp>
#include <mutex>
#include <span>

namespace daw::test
{
/** Records the note-ons that reach a track's plugin chain, with their song times. */
class NoteProbe final : public te::Plugin
{
public:
    static constexpr const char* xmlTypeName = "noteProbe";
    struct Event { int pitch; double seconds; };
    static inline std::vector<Event> events;
    static inline std::mutex lock;          // tracks render on several threads

    explicit NoteProbe (te::PluginCreationInfo info) : Plugin (info) {}
    ~NoteProbe() override { notifyListenersOfDeletion(); }

    juce::String getName() const override              { return "Note Probe"; }
    juce::String getPluginType() override              { return xmlTypeName; }
    juce::String getSelectableDescription() override   { return getName(); }
    void initialise (const te::PluginInitialisationInfo&) override {}
    void deinitialise() override {}
    bool takesMidiInput() override                     { return true; }
    bool producesAudioWhenNoAudioInput() override      { return true; }     // or the renderer skips the track
    BusLayout getBusses() const override               { return BusLayout::singleStereoInOut(); }

    void applyToBuffer (const te::PluginRenderContext& context) override
    {
        if (context.bufferForMidiMessages != nullptr)
            for (auto& m : *context.bufferForMidiMessages)
                if (const std::scoped_lock hold (lock); m.isNoteOn())
                    events.push_back ({ m.getNoteNumber(), context.editTime.getStart().inSeconds() + m.getTimeStamp() });
    }
};

/** A mono file at 44.1 kHz. */
inline void writeAudio (const juce::File& file, std::span<const float> samples)
{
    juce::AudioBuffer<float> audio (1, (int) samples.size());
    std::copy (samples.begin(), samples.end(), audio.getWritePointer (0));
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    const auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (1).withBitsPerSample (24));
    REQUIRE (writer != nullptr);
    REQUIRE (writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()));
}

/** The same with one value all through. */
inline void writeConstant (const juce::File& file, float value, int numSamples)
{
    writeAudio (file, std::vector<float> ((std::size_t) numSamples, value));
}

struct RenderSettings
{
    double from = 0, to = 0;            // in seconds; the whole song if `to` is zero
    int blockSize = 512, bitDepth = 16;
    double sampleRate = 44100;
};

struct EngineFixture
{
    std::unique_ptr<te::Engine> engine = createEngine ("AINativeDAW-tests");

    EngineFixture()     { engine->getPluginManager().createBuiltInType<NoteProbe>(); }

    std::unique_ptr<Project> newProject()
    {
        auto project = createProject (*engine);
        project->edit().tempoSequence.getTempo (0)->setBpm (120.0);
        project->undo().clearUndoHistory();
        return project;
    }

    /** Renders the song to audio. */
    juce::AudioBuffer<float> renderAudio (const Project& project, const RenderSettings& settings = {})
    {
        juce::TemporaryFile file (".wav");
        renderTo (file.getFile(), project, settings);
        juce::WavAudioFormat wav;
        const std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (file.getFile().createInputStream().release(), true));
        REQUIRE (reader != nullptr);
        juce::AudioBuffer<float> audio ((int) reader->numChannels, (int) reader->lengthInSamples);
        reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
        return audio;
    }

    /** Renders the whole song and returns the notes that reached any instrument, in time order. */
    std::vector<NoteProbe::Event> render (const Project& project, const RenderSettings& settings = {})
    {
        auto& edit = project.edit();

        for (auto* track : te::getAudioTracks (edit))
            if (track->pluginList.findFirstPluginOfType<NoteProbe>() == nullptr)
                track->pluginList.insertPlugin (edit.getPluginCache().createNewPlugin (NoteProbe::xmlTypeName, {}), 0, nullptr);

        NoteProbe::events.clear();
        juce::TemporaryFile file (".wav");
        renderTo (file.getFile(), project, settings);

        std::stable_sort (NoteProbe::events.begin(), NoteProbe::events.end(), [] (auto& a, auto& b) { return a.seconds < b.seconds; });
        return NoteProbe::events;
    }

private:
    void renderTo (const juce::File& destination, const Project& project, const RenderSettings& settings)
    {
        auto& edit = project.edit();

        // As an export does it. Otherwise devices play as they do live, where a recording that isn't read in time is cut
        // short, and with a sound card the engine may play the project meanwhile.
        const te::Edit::ScopedRenderStatus isRendering (edit, false);
        devices::waitForSamples (edit);
        prepareStretchedClips (edit, false);

        te::Renderer::Parameters parameters (edit);
        parameters.destFile = destination;
        parameters.audioFormat = engine->getAudioFileFormatManager().getWavFormat();
        parameters.time = { te::TimePosition::fromSeconds (settings.from), settings.to > 0 ? te::TimePosition::fromSeconds (settings.to) : te::toPosition (edit.getLength()) };
        parameters.blockSizeForAudio = settings.blockSize;
        parameters.sampleRateForAudio = settings.sampleRate;
        parameters.bitDepth = settings.bitDepth;
        parameters.tracksToDo = te::toBitSet (te::getAllTracks (edit));

        std::atomic<float> progress { 0.0f };
        te::Renderer::RenderTask task ("Test render", parameters, &progress, nullptr);
        while (task.runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain) {}
        INFO (task.errorMessage);
        REQUIRE (task.errorMessage.isEmpty());
    }
};
}
