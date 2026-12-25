#include "MainWindow.h"
#include "engine/AudioDevice.h"
#include "engine/EngineHost.h"
#include "engine/FormerName.h"
#include "library/Presets.h"
#include "plugins/CrashNote.h"
#include "plugins/LoadGuard.h"
#include "plugins/PluginLibrary.h"
#include "sampled/Packs.h"
#include "ui/theme/LookAndFeel.h"

namespace daw::app
{
class Application final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override        { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override     { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override              { return true; }

    void initialise (const juce::String& commandLine) override
    {
        if (plugins::startScanProcess (commandLine)) return;

        takeOverFormerFolders();
        juce::PropertiesFile::Options options;
        options.applicationName = getApplicationName();
        options.folderName = settingsFolder();
        options.filenameSuffix = ".settings";
        options.osxLibrarySubFolder = "Application Support";
        options.millisecondsBeforeSaving = 1000;            // after the last change, so that little is lost if the program is killed
        settings.setStorageParameters (options);

        juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
        findSounds();
        presets::setUserFolder (settings.getUserSettings()->getFile().getSiblingFile ("Presets"));
        engine = createEngine (getApplicationName());
        plugins::crashnote::watch (plugins::LoadGuard::folderOf (*engine));
        openAudioDevice (*engine);
        window = std::make_unique<MainWindow> (*engine, *settings.getUserSettings());

        plugins::PluginLibrary::of (*engine).startScan ({});       // quick, unless there is something new

        if (const juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (commandLine.unquoted())); commandLine.isNotEmpty() && file.existsAsFile())
            window->open (file);
    }

    void shutdown() override
    {
        window.reset();
        engine.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    /** On a Mac, a song that was chosen in the Finder or among the recent documents. */
    void anotherInstanceStarted (const juce::String& files) override
    {
        const auto first = juce::StringArray::fromTokens (files, true)[0].unquoted();
        if (window != nullptr && juce::File::isAbsolutePath (first)) window->openInstead (juce::File (first));
    }

    void systemRequestedQuit() override                     { if (window != nullptr) window->quit(); else quit(); }

private:
    /** On a Mac the engine's settings are in a folder beside that of the application's, elsewhere in the same one. */
    void takeOverFormerFolders()
    {
        const auto data = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
        for (auto& folder : { data, data.getChildFile ("Application Support") })
            takeOver (folder.getChildFile (formerName), folder.getChildFile (getApplicationName()));
    }

    /** Whoever makes sound packs names a folder with DAW_SOUNDS and wants to hear those and no others. */
    void findSounds()
    {
        if (! sampled::packFolder().empty()) return;
        sampled::setPackFolder (pathOf (settings.getUserSettings()->getFile().getSiblingFile ("Sounds")));
        sampled::setApplicationPackFolder (sampled::packsThatCameWith (pathOf (juce::File::getSpecialLocation (juce::File::currentExecutableFile))));
    }

    static std::filesystem::path pathOf (const juce::File& file)
    {
        const auto text = file.getFullPathName().toStdString();
        return { std::u8string (text.begin(), text.end()) };
    }

    /** JUCE would make a visible folder in the user's home on Linux, where settings belong in ~/.config. */
    juce::String settingsFolder()
    {
       #if JUCE_LINUX
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile (getApplicationName()).getFullPathName();
       #else
        return getApplicationName();
       #endif
    }

    juce::ApplicationProperties settings;
    ui::LookAndFeel lookAndFeel;
    std::unique_ptr<te::Engine> engine;
    std::unique_ptr<MainWindow> window;
};
}

START_JUCE_APPLICATION (daw::app::Application)
