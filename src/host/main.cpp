#include "engine/EngineHost.h"
#include "engine/Transport.h"
#include "library/Presets.h"
#include "library/SoundLibrary.h"
#include "mcp/AgentAccess.h"
#include "mcp/protocol/Address.h"
#include "platform/MessageThread.h"
#include "plugins/PluginLibrary.h"
#include "sampled/Packs.h"
#include <csignal>
#include <iostream>

// An empty project without a window that agents can work on, for tests and for trying out models.
namespace
{
constexpr const char* usage =
    "daw-headless opens an empty project and lets agents connect to it.\n"
    "  --socket <address>   where to listen, if not in the usual place\n"
    "  --script <file>      run a script first, as the user\n"
    "  --samples <folder>   let agents find and use the audio files in it; may be repeated\n"
    "  --exports <folder>   let agents export into it; may be repeated\n"
    "  --presets <folder>   where presets are saved and found; without it only the factory ones\n"
    "  --sound-packs <folder>  where recorded instruments are, if not the ones beside the program\n"
    "  --propose-only       agents may only make proposals\n";

volatile std::sig_atomic_t shouldQuit = 0;

struct QuitOnSignal final : juce::Timer
{
    QuitOnSignal()
    {
        for (const int signal : { SIGINT, SIGTERM }) std::signal (signal, [] (int) { shouldQuit = 1; });
        startTimer (100);
    }

    void timerCallback() override
    {
        if (shouldQuit) juce::MessageManager::getInstance()->stopDispatchLoop();
    }
};

int fail (const std::string& message)
{
    std::cerr << "daw-headless: " << message << std::endl;
    return 1;
}
}

int main (int argc, char** argv)
{
    daw::MessageThread messageThread;

    if (daw::plugins::startScanProcess (juce::StringArray (argv + 1, argc - 1).joinIntoString (" ")))
    {
        messageThread.run();
        return 0;
    }

    std::string address = daw::mcp::defaultAddress(), script;
    std::vector<juce::File> sampleFolders, exportFolders;
    juce::File presetFolder;
    auto permission = daw::ai::Permission::applyDirectly;

    for (int i = 1; i < argc; ++i)
    {
        const std::string option (argv[i]);

        if (option == "--socket" && i + 1 < argc)
        {
            address = argv[++i];
        }
        else if (option == "--script" && i + 1 < argc)
        {
            const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (juce::CharPointer_UTF8 (argv[++i])));
            if (! file.existsAsFile()) return fail ("there is no " + file.getFullPathName().toStdString());
            script = file.loadFileAsString().toStdString();
        }
        else if (option == "--samples" && i + 1 < argc)
        {
            sampleFolders.push_back (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (juce::CharPointer_UTF8 (argv[++i]))));
        }
        else if (option == "--exports" && i + 1 < argc)
        {
            exportFolders.push_back (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (juce::CharPointer_UTF8 (argv[++i]))));
        }
        else if (option == "--presets" && i + 1 < argc)
        {
            presetFolder = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (juce::CharPointer_UTF8 (argv[++i])));
        }
        else if (option == "--sound-packs" && i + 1 < argc)
        {
            daw::sampled::setPackFolder (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (juce::CharPointer_UTF8 (argv[++i]))).getFullPathName().toStdString());
        }
        else if (option == "--propose-only")
        {
            permission = daw::ai::Permission::proposeOnly;
        }
        else
        {
            std::cerr << usage;
            return option == "--help" ? 0 : 2;
        }
    }

    if (daw::sampled::packFolder().empty())
        daw::sampled::setApplicationPackFolder (daw::sampled::packsThatCameWith (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName().toStdString()));

    if (presetFolder != juce::File()) daw::presets::setUserFolder (presetFolder);
    const auto engine = daw::createEngine ("SpritzDAW-headless");
    daw::commands::Session session (daw::createProject (*engine));

    if (! script.empty())
        if (const auto outcome = session.run (script, { "Initial project" }); ! outcome)
            return fail (outcome.error().message);

    daw::library::SoundLibrary sounds (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("daw-headless.sounds"));
    auto soundFolders = daw::library::SoundLibrary::foldersOfPacks();
    for (auto& folder : sampleFolders) soundFolders.push_back ({ folder, true });
    sounds.setFolders (std::move (soundFolders));

    daw::Transport transport (session.project());
    daw::Exporter exporter;
    daw::mcp::AgentAccess agents (exporter);
    agents.setPermission (permission);
    agents.setSampleFolders (sampleFolders);
    agents.setSounds (&sounds);
    agents.setExportFolders (exportFolders);
    agents.open (session, transport);

    if (const auto status = agents.start (address); ! status)
        return fail (status.error().message);

    std::cout << "listening at " << address << std::endl;
    const QuitOnSignal quit;
    messageThread.run();
    return 0;
}
