#include "EngineHost.h"
#include "devices/DevicePlugin.h"
#include "dsp/core/BackgroundWorker.h"
#include "engine/Metronome.h"
#include "engine/OutputNodes.h"
#include "engine/StretchedClips.h"
#include "engine/TrackTap.h"
#include "model/AudioClips.h"
#include "model/Patterns.h"
#include "model/SoloedReturns.h"
#include "model/SongLoop.h"
#include "modulation/FollowerNode.h"
#include "plugins/LoadGuard.h"
#include "plugins/PluginLibrary.h"

namespace daw
{
namespace
{
class Behavior final : public te::EngineBehaviour
{
public:
    te::EditLimits getEditLimits() override
    {
        te::EditLimits limits;
        limits.maxNumTracks = 4000;
        limits.maxClipsInTrack = 100000;
        limits.maxPluginsOnTrack = 64;
        limits.maxNumMasterPlugins = 64;
        return limits;
    }

    // Stretch audio in real time rather than rendering proxy files.
    ClipDefaults getClipDefaults() override
    {
        ClipDefaults defaults;
        defaults.useProxyFile = false;
        return defaults;
    }

    std::shared_ptr<void> aboutToLoadPlugin (te::ExternalPlugin& plugin) override      { return std::make_shared<plugins::LoadGuard> (plugin.engine, plugin.desc); }

    // Notes, clips and files keep their speed when the meter changes from 4/4 to 6/8.
    bool lengthOfOneBeatDependsOnTimeSignature() override { return false; }

    juce::AudioBuffer<float> createClickSound (bool isFirstOfBar, double sampleRate) override  { return metronome::makeClick (isFirstOfBar, sampleRate); }
    int getNumberOfCPUsToUseForAudio() override  { return audioThreads > 0 ? audioThreads : EngineBehaviour::getNumberOfCPUsToUseForAudio(); }
    int audioThreads = 0;

    // Opening an input triggers the microphone prompt, so wait until one is needed.
    bool shouldOpenAudioInputByDefault() override { return false; }
    juce::File getFileForNewAudioRecording (te::Track& track, const juce::String& extension) override
    {
        const auto name = track.getName().isNotEmpty() ? track.getName() : juce::String ("Recording");
        const auto folder = recordingFolder (track.edit);
        folder.createDirectory();
        return folder.getNonexistentChildFile (juce::File::createLegalFileName (name + " " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M.%S")), extension, false);
    }

    bool shouldProcessAuxSendWhenTrackIsMuted (te::AuxSendPlugin& send) override { return send.state.hasProperty (ids::sendsMuted) || solo::feedsSoloedReturn (send); }
    bool autoAddClipEdgeFades() override          { return true; }

    juce::MidiMessageSequence createPlaybackMidiSequence (const te::MidiList& list, te::MidiClip& clip,
                                                          te::MidiList::TimeBase timeBase, bool generateMPE) override
    {
        if (patterns::isPlacement (clip))
            return patterns::createPlaybackSequence (clip);

        return EngineBehaviour::createPlaybackMidiSequence (list, clip, timeBase, generateMPE);
    }

    std::vector<te::tempo::TempoChange> getTemposOfFile (te::AudioClipBase& clip) override
    {
        const auto* wave = dynamic_cast<const te::WaveAudioClip*> (&clip);
        return wave != nullptr ? audioclips::temposOf (*wave) : std::vector<te::tempo::TempoChange> {};
    }

    std::optional<std::pair<te::TimeDuration, te::TimeDuration>> getFades (te::AudioClipBase& clip) override
    {
        const auto* wave = dynamic_cast<const te::WaveAudioClip*> (&clip);
        const auto edges = wave != nullptr ? audioclips::edgeFades (*wave) : std::pair (0.0, 0.0);
        return std::pair (std::max (clip.getFadeIn(), te::TimeDuration::fromSeconds (edges.first)), std::max (clip.getFadeOut(), te::TimeDuration::fromSeconds (edges.second)));
    }

    std::optional<StretchedAudio> getStretchedAudio (te::AudioClipBase& clip, bool isForRendering) override
    {
        auto* wave = dynamic_cast<te::WaveAudioClip*> (&clip);
        const auto kept = wave != nullptr ? stretched->find (*wave, isForRendering) : std::nullopt;
        return kept ? std::optional<StretchedAudio> ({ kept->file, kept->offset, kept->loop }) : std::nullopt;
    }

    te::Modifier* createModulator (te::Edit& edit, const juce::ValueTree& state) override   { return new modulation::Modulator (edit, state); }
    bool isHeardByModulators (te::Track& track) override                                    { return modulation::isFollowed (track) || solo::feedsSoloedReturn (track); }

    std::unique_ptr<te::graph::Node> createInputNodeForPlugin (te::Plugin& plugin, std::unique_ptr<te::graph::Node> input, te::graph::PlayHeadState& playHead,
                                                               bool isForRendering, const SoundOfTrack& soundOf) override
    {
        return modulation::tapInput (plugin, outputs::receive (plugin, std::move (input)), playHead, isForRendering, soundOf);
    }

    bool usesMoreOutputs (te::Plugin& plugin) override      { return outputs::areUsed (plugin); }
    std::unique_ptr<te::graph::Node> createOutputNodeForPlugin (te::Plugin& plugin, std::unique_ptr<te::graph::Node> node) override     { return outputs::send (plugin, std::move (node)); }

    std::unique_ptr<StretchedClips> stretched;          // for as long as there is an engine
};

class UI final : public te::UIBehaviour
{
public:
    // The default implementation asserts and never runs the task.
    void runTaskWithProgressBar (te::ThreadPoolJobWithProgress& task) override
    {
        while (task.runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain) {}
    }

    std::unique_ptr<juce::Component> createPluginWindow (te::PluginWindowState& state) override
    {
        auto* window = dynamic_cast<te::Plugin::WindowState*> (&state);
        return window != nullptr && createWindow ? createWindow (window->plugin) : nullptr;
    }

    // The engine tells its own user things like "Converted to submix track" in balloons and boxes.
    // Here they answer nothing that anybody asked, and commands report what goes wrong themselves.
    void showWarningAlert (const juce::String& title, const juce::String& message) override     { log (title + ": " + message); }
    void showInfoMessage (const juce::String& message) override                                 { log (message); }
    void showWarningMessage (const juce::String& message) override                              { log (message); }

    PluginWindowFactory createWindow;

private:
    static void log (const juce::String& message)       { juce::Logger::writeToLog ("Engine: " + message); }
};
}

void setPluginWindowFactory (te::Engine& engine, PluginWindowFactory factory)
{
    dynamic_cast<UI&> (engine.getUIBehaviour()).createWindow = std::move (factory);
}

void setAudioThreads (te::Engine& engine, int number)
{
    dynamic_cast<Behavior&> (engine.getEngineBehaviour()).audioThreads = number;
}

void prepareStretchedClips (te::Edit& edit, const std::atomic<bool>& isCanceled)
{
    dynamic_cast<Behavior&> (edit.engine.getEngineBehaviour()).stretched->prepare (edit, isCanceled);
}

juce::File recordingFolder (const te::Edit& edit)
{
    const auto project = edit.editFileRetriever ? edit.editFileRetriever() : juce::File();
    const auto parent = project != juce::File() ? project.getParentDirectory()
                                                : juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("SpritzDAW");
    return parent.getChildFile ("Recordings");
}

namespace
{
/** Ends with JUCE, and so before main() does. */
struct DspWorkers final : private juce::DeletedAtShutdown
{
    ~DspWorkers() override      { dsp::BackgroundWorker::endAll(); clearSingletonInstance(); }
    JUCE_DECLARE_SINGLETON_INLINE (DspWorkers, false)
};
}

std::unique_ptr<te::Engine> createEngine (const juce::String& applicationName)
{
    (void) DspWorkers::getInstance();
    auto engine = std::make_unique<te::Engine> (applicationName, std::make_unique<UI>(), std::make_unique<Behavior>());
    dynamic_cast<Behavior&> (engine->getEngineBehaviour()).stretched = std::make_unique<StretchedClips> (engine->getPropertyStorage().getAppCacheFolder().getChildFile ("Stretched"));

    // Tracktion otherwise answers a block that took too long with silence, cut off without a fade and for several blocks. One
    // that comes late is heard as a click at most, and often not at all.
    engine->getDeviceManager().setCpuLimitBeforeMuting (std::numeric_limits<double>::max());

    engine->getPluginManager().createBuiltInType<devices::DevicePlugin>();
    engine->getPluginManager().createBuiltInType<TrackTap>();
    engine->getPluginManager().createBuiltInType<PluginOutput>();
    plugins::PluginLibrary::of (*engine);
    return engine;
}

std::unique_ptr<Project> createProject (te::Engine& engine)
{
    auto project = openProject (engine, te::createEmptyEdit (engine));
    if (project != nullptr) songloop::write (*project, {});
    return project;
}

std::unique_ptr<Project> openProject (te::Engine& engine, juce::ValueTree state)
{
    te::Edit::Options options { engine, std::move (state), te::ProjectItemID::createNewID (te::ProjectID {}) };
    options.numUndoLevelsToStore = 500;
    options.defaultMasterVolumedB = 0.0f;
    options.numAudioTracks = 0;
    auto edit = te::Edit::createEdit (options);
    return edit != nullptr ? std::make_unique<Project> (std::move (edit)) : nullptr;
}
}
