#include "MainWindow.h"
#include "commands/MidiFileCommands.h"
#include "commands/PluginCommands.h"
#include "engine/Backups.h"
#include "engine/ProjectFile.h"
#include "ui/shell/AboutPanel.h"
#include "ui/shell/AudioSettings.h"
#include "ui/shell/CreditsPanel.h"
#include "ui/shell/ExportPanel.h"
#include "ui/shell/ShortcutsPanel.h"
#include "ui/theme/Logo.h"

namespace daw::app
{
namespace
{
constexpr const char* placeSetting = "windowPlace";
constexpr const char* layoutSetting = "layout";
constexpr const char* deviceWindowsSetting = "deviceWindows";
constexpr const char* mixerSetting = "mixer";
constexpr const char* recentSetting = "recentSongs";
constexpr const char* lastFoldersSetting = "lastFolders";

juce::File recoveryFolder (const juce::PropertiesFile& settings)     { return settings.getFile().getSiblingFile ("Recovery"); }
}

MainWindow::MainWindow (te::Engine& e, juce::PropertiesFile& s)
    : DocumentWindow ("SpritzDAW", ui::color::ground, DocumentWindow::allButtons), engine (e), settingsFile (s), settings (loadSettings (s)), recovery (recoveryFolder (s), files), templates (s.getFile().getSiblingFile ("Templates")),
      sounds (s.getFile().getSiblingFile ("Sounds.index")), phrases (s.getFile().getSiblingFile ("Examples")), player (e.getDeviceManager().deviceManager)
{
    ui::motion::apply (settings.motion);
    loadBrowser();
    keptSounds.setOfUser();
    layouts.read (settingsFile.getValue (layoutSetting));
    layouts.onChange = [this] { settingsFile.setValue (layoutSetting, layouts.toText()); };
    recentSongs.fromText (settingsFile.getValue (recentSetting));
    recentSongs.onChanged = [this] (const juce::String& all) { settingsFile.setValue (recentSetting, all); };
    ui::LastFolders::get().fromText (settingsFile.getValue (lastFoldersSetting));
    ui::LastFolders::get().onChanged = [this] (const juce::String& all) { settingsFile.setValue (lastFoldersSetting, all); };
    sounds.addListener (this);
    agents.setSounds (&sounds);
    setUsingNativeTitleBar (true);
    setResizable (true, false);
    agents.setPermission (settings.agentsMayApply ? ai::Permission::applyDirectly : ai::Permission::proposeOnly);
    agents.setExportFolders (settings.exportFolders);
    crashedPlugins = plugins::PluginLibrary::of (engine).takeCrashed();
    show (std::make_unique<Document> (engine));
    view()->beginNew();

    // A place from last time may be on a display that is gone; JUCE moves the window back then.
    if (! restoreWindowStateFromString (settingsFile.getValue (placeSetting)))
    {
        const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        const auto screen = display != nullptr ? display->userBounds.getSmallestIntegerContainer() : juce::Rectangle<int> (1600, 1000);
        centreWithSize (juce::jmin (1600, screen.getWidth()), juce::jmin (1000, screen.getHeight() - 30));
    }

    setResizeLimits (1100, 700, 16000, 16000);
    setVisible (true);
    showIcon();
    view()->views().keep();                             // what is seen now stays, also when the window gets another size
    isPlaced = true;

    letAgentsConnect (settings.agentsMayConnect);
    if (connectionProblem) view()->say ("Agents can't connect: " + ui::toJuce (connectionProblem->message), true);
}

MainWindow::~MainWindow()
{
    isClosing = true;
    ui::LastFolders::get().onChanged = {};
    saveBrowser();
    sounds.removeListener (this);
    if (document != nullptr) document->session().removeListener (this);
    setSystemMenu (false);
    clearContentComponent();
    agents.close();
    autosave.reset();
}

void MainWindow::show (std::unique_ptr<Document> next, std::optional<Recovery::Copy> recoveredFrom)
{
    const bool hadKeyboard = hasKeyboardFocus (true);   // it goes with the view that has it
    if (document != nullptr) document->session().removeListener (this);
    setSystemMenu (false);
    clearContentComponent();
    agents.close();

    exportWindow.reset();                               // its ranges are of the old project
    if (autosave != nullptr) autosave->discard();       // whoever wanted to keep the work has saved it by now
    autosave.reset();
    document = std::move (next);
    autosave = std::make_unique<Autosave> (*document, recovery, std::move (recoveredFrom));
    autosave->setInterval (settings.autosaveSeconds);
    autosave->onProblem = [this] (const juce::String& text) { view()->say (text, true); };
    document->transport().setStaysWhereStopped (settings.staysWhereStopped);
    agents.open (document->session(), document->transport());
    allowSampleFolders();
    document->session().addListener (this);

    ui::MainView::Host host;

    // Later, because opening another project deletes the view that asks for it.
    host.perform = [window = SafePointer (this)] (ui::Action a)
    {
        juce::MessageManager::callAsync ([window, a] { if (window != nullptr) window->perform (a); });
    };

    host.audioStatus = [this] { return audioDeviceStatus (engine); };
    host.proposals = agents.proposals();
    host.exportProgress = [this] { return exporter.progress(); };
    host.browser.emplace (ui::LibraryView::Host { sounds, keptSounds, player, phrases, browser,
                                                  [this] (std::function<void (juce::File)> chosen) { chooseSoundFolder (std::move (chosen)); },
                                                  [this] { locateFiles(); } });
    host.layouts = &layouts;
    host.templates = [this] { return templates.names(); };
    host.newFromTemplate = [window = SafePointer (this)] (const juce::String& name)
    {
        juce::MessageManager::callAsync ([window, name] { if (window != nullptr) window->startFrom (name); });
    };
    host.openProject = [window = SafePointer (this)] (const juce::File& song)
    {
        juce::MessageManager::callAsync ([window, song] { if (window != nullptr) window->openInstead (song); });
    };
    host.recentSongs = [this]
    {
        return recentSongs.menu ([window = SafePointer (this)] (juce::File song)
        {
            juce::MessageManager::callAsync ([window, song] { if (window != nullptr) window->openInstead (song); });
        });
    };
    host.mixerChoices = settingsFile.getValue (mixerSetting);
    host.mixerChosen = [this] (const juce::String& chosen) { settingsFile.setValue (mixerSetting, chosen); };
    host.deviceWindows = settingsFile.getValue (deviceWindowsSetting);
    host.deviceWindowsChanged = [this] (const juce::String& all) { settingsFile.setValue (deviceWindowsSetting, all); };
   #if JUCE_MAC
    host.hasSystemMenuBar = true;
   #endif
    setContentOwned (new ui::MainView (document->session(), document->transport(), std::move (host)), false);
    setSystemMenu (true);
    if (hadKeyboard) view()->takeFocus();
    updateTitle();
    offerRecovery();
}

/** Agents may use the samples that are kept with the project, and those in folders that the
    user has let them use, in the settings or in the library. */
void MainWindow::allowSampleFolders()
{
    auto folders = settings.sampleFolders;
    if (document->file() != juce::File()) folders.push_back (document->file().getParentDirectory());
    for (auto& f : sounds.folders()) if (f.mayAgentsUse) folders.push_back (f.file);
    agents.setSampleFolders (std::move (folders));
}

/** Windows and macOS take it from the program's file. */
void MainWindow::showIcon()
{
   #if JUCE_LINUX
    juce::Image icon (juce::Image::ARGB, 128, 128, true);
    {
        juce::Graphics g (icon);
        const auto area = icon.getBounds().toFloat();
        g.setColour (juce::Colour (0xff0d0f0d));
        g.fillRoundedRectangle (area.reduced (3.0f), 25.0f);
        ui::drawLogo (g, area.reduced (20.0f));
    }
    if (auto* peer = getPeer()) peer->setIcon (icon);
   #endif
}

void MainWindow::updateTitle()
{
    setName (document->name() + (document->hasChanges() ? " (edited)" : "") + " - SpritzDAW");
}

void MainWindow::moved()
{
    DocumentWindow::moved();
    keepPlace();
}

void MainWindow::resized()
{
    DocumentWindow::resized();
    keepPlace();
}

void MainWindow::keepPlace()        { if (isPlaced) settingsFile.setValue (placeSetting, getWindowStateAsString()); }

//==============================================================================
void MainWindow::perform (ui::Action a)
{
    switch (a)
    {
        case ui::Action::newProject:    return afterSavingChanges ([this] { show (std::make_unique<Document> (engine, nextRevision())); view()->beginNew(); });
        case ui::Action::openProject:   return afterSavingChanges ([this] { chooseFileToOpen(); });
        case ui::Action::save:          return save (false);
        case ui::Action::saveAs:        return save (true);
        case ui::Action::saveAsTemplate: return saveAsTemplate();
        case ui::Action::quit:          return quit();

        case ui::Action::collectFiles:
            // The project needs a folder before anything can be copied there.
            if (document->file() == juce::File()) return save (true, [this] { collectFiles(); });
            return collectFiles();

        case ui::Action::locateFiles:   return locateFiles();

        case ui::Action::exportAudio:   return showExport();
        case ui::Action::exportMidi:    return exportMidi();
        case ui::Action::settings:      return showSettings();
        case ui::Action::soundCredits:  return showCredits();
        case ui::Action::about:         return showAbout();
        case ui::Action::showShortcuts: return showShortcuts();
        case ui::Action::openDemo:      return openDemo();
        default:                        return;
    }
}

void MainWindow::showCredits()
{
    if (creditsWindow != nullptr) return creditsWindow->toFront (true);
    creditsWindow = std::make_unique<ToolWindow> ("Sound credits", std::make_unique<ui::CreditsPanel>(), this, [this] { creditsWindow.reset(); });
}

void MainWindow::showAbout()
{
    if (aboutWindow != nullptr) return aboutWindow->toFront (true);
    aboutWindow = std::make_unique<ToolWindow> ("About SpritzDAW", std::make_unique<ui::AboutPanel> (juce::JUCEApplication::getInstance()->getApplicationVersion(), [this] { showCredits(); }),
                                                this, [this] { aboutWindow.reset(); });
}

/** On a Mac, where the menus are at the top of the screen. They belong to the view, so they go before it does. */
void MainWindow::setSystemMenu ([[maybe_unused]] bool isShown)
{
   #if JUCE_MAC
    const auto own = isShown ? view()->applicationMenu() : juce::PopupMenu();
    juce::MenuBarModel::setMacMainMenu (isShown ? &view()->menuModel() : nullptr, isShown ? &own : nullptr);
   #endif
}

void MainWindow::showShortcuts()
{
    if (shortcutsWindow != nullptr) return shortcutsWindow->toFront (true);
    shortcutsWindow = std::make_unique<ToolWindow> ("Keyboard shortcuts", std::make_unique<ui::ShortcutsPanel>(), this, [this] { shortcutsWindow.reset(); });
}

void MainWindow::showSettings()
{
    if (settingsWindow != nullptr) return settingsWindow->toFront (true);

    ui::SettingsPanel::Host host;
    host.changed = [this] (const ui::Settings& s) { applySettings (s); };
    host.chooseFolder = [this] (std::function<void (juce::File)> chosen) { fileDialog.chooseFolder ("Let agents use a folder", std::move (chosen)); };
    host.agents = [this]() -> Result<std::vector<std::string>>
    {
        if (connectionProblem) return *connectionProblem;
        return agents.connected();
    };
    host.bridge = ui::AgentSetup::bridgeBeside (juce::File::getSpecialLocation (juce::File::currentExecutableFile));

    auto devices = std::make_unique<ui::AudioSettings> (engine);
    settingsWindow = std::make_unique<ToolWindow> ("Settings", std::make_unique<ui::SettingsPanel> (settings, std::move (host), std::move (devices)),
                                                   this, [this] { settingsWindow.reset(); });
}

void MainWindow::applySettings (const ui::Settings& next)
{
    const auto before = std::exchange (settings, next);
    saveSettings (settingsFile, settings);
    ui::motion::apply (settings.motion);
    if (settings.autosaveSeconds != before.autosaveSeconds) autosave->setInterval (settings.autosaveSeconds);
    if (settings.agentsMayConnect != before.agentsMayConnect) letAgentsConnect (settings.agentsMayConnect);
    agents.setPermission (settings.agentsMayApply ? ai::Permission::applyDirectly : ai::Permission::proposeOnly);
    agents.setExportFolders (settings.exportFolders);
    allowSampleFolders();
    document->transport().setStaysWhereStopped (settings.staysWhereStopped);
}

void MainWindow::letAgentsConnect (bool mayConnect)
{
    connectionProblem.reset();
    agents.stop();
    if (! mayConnect) return;
    if (const auto status = agents.start(); ! status) connectionProblem = status.error();
}

/** Beside the song, until something was exported to another place. */
juce::File MainWindow::exportFolder() const
{
    return ui::LastFolders::get().of (ui::LastFolders::Kind::exports, document->file() != juce::File() ? document->file().getParentDirectory() : juce::File());
}

void MainWindow::exportMidi()
{
    fileDialog.save ("Export notes to", ui::LastFolders::Kind::exports, exportFolder().getChildFile (document->name() + ".mid"), "*.mid", [this] (const juce::File& file)
    {
        const auto written = document->session().perform<commands::MidiExport> ({ file.withFileExtension ("mid").getFullPathName().toStdString() });
        view()->say (written ? "Wrote " + file.withFileExtension ("mid").getFileName() : ui::toJuce (written.error().message), ! written);
    });
}

void MainWindow::showExport()
{
    if (exportWindow != nullptr) return exportWindow->toFront (true);

    // The folder of the last export stays, but the name follows the project.
    const auto extension = exportOptions.file != juce::File() ? exportOptions.file.getFileExtension() : juce::String (".wav");
    exportOptions.file = exportFolder().getChildFile (document->name() + extension);

    ui::ExportPanel::Host host;
    host.start = [this] (const ExportOptions& options)
    {
        exportOptions = options;
        ui::LastFolders::get().set (ui::LastFolders::Kind::exports, options.file.getParentDirectory());
        return exporter.start (document->session().project(), options);
    };
    host.chooseFile = [this] (const juce::File& suggestion, std::function<void (juce::File)> chosen) { fileDialog.save ("Export to", ui::LastFolders::Kind::exports, suggestion, "*.wav;*.aiff;*.aif;*.flac;*.mp3", std::move (chosen)); };
    host.close = [this] { exportWindow->closeButtonPressed(); };

    auto ranges = ui::ExportPanel::rangesIn (view()->state(), view()->song().selectedRange());
    exportWindow = std::make_unique<ToolWindow> ("Export", std::make_unique<ui::ExportPanel> (exporter, std::move (host), exportOptions, std::move (ranges)),
                                                 this, [this] { exportWindow.reset(); });
}

void MainWindow::quit()
{
    if (exporter.progress())
    {
        const auto options = juce::MessageBoxOptions()
            .withIconType (juce::MessageBoxIconType::NoIcon)
            .withTitle ("Quit during an export?")
            .withMessage ("The export isn't finished, and quitting stops it.")
            .withButton ("Stop it and quit", 1)
            .withButton ("Cancel", 0)
            .withAssociatedComponent (this);

        question = juce::AlertWindow::showScopedAsync (options, [this] (int answer)
        {
            if (answer != 1) return;
            exporter.stop();
            quit();
        });
        return;
    }

    afterSavingChanges ([this]
    {
        autosave->discard();
        juce::JUCEApplication::quit();
    });
}

void MainWindow::open (const juce::File& file)
{
    juce::ValueTree history;
    auto project = projectfile::open (engine, file, &history);
    if (! project) return view()->say (ui::toJuce (project.error().message), true);

    // Saving an old version should ask where, rather than replace the project or the backup.
    Document::Origin origin { file };
    if (backups::isBackup (file)) origin = { {}, file.getFileNameWithoutExtension(), true };
    else                          recentSongs.add (file);
    ui::LastFolders::get().set (ui::LastFolders::Kind::songs, (backups::isBackup (file) ? backups::projectOf (file) : file).getParentDirectory());
    origin.history = history;
    show (std::make_unique<Document> (std::move (*project), origin, nextRevision()));
    reportWhatIsMissing();
}

void MainWindow::openInstead (const juce::File& file)       { afterSavingChanges ([this, file] { open (file); }); }

void MainWindow::reportWhatIsMissing()
{
    const auto& project = document->session().project();
    juce::StringArray said;
    if (const auto missing = projectfile::missingFiles (project); ! missing.empty())
        said.add (missing.front().getFileName() + (missing.size() == 1 ? " is missing" : " and " + juce::String (missing.size() - 1) + (missing.size() == 2 ? " more file" : " more files") + " are missing"));
    else if (const auto sounds = projectfile::missingSounds (project); ! sounds.empty())
        said.add (ui::toJuce (sounds.front()) + (sounds.size() > 1 ? ". " + juce::String (sounds.size() - 1) + " more can't be played either" : juce::String()));

    if (const auto plugins = commands::whatIsNotLoaded (project); ! plugins.empty()) said.add (ui::toJuce (plugins));
    if (! said.isEmpty()) view()->say (said.joinIntoString (". "), true);
}

void MainWindow::chooseFileToOpen()
{
    fileDialog.open ("Open project", ui::LastFolders::Kind::songs, projectfile::pattern, [this] (const juce::File& file) { open (file); });
}

void MainWindow::save (bool shouldAskWhere, std::function<void()> afterward)
{
    if (! shouldAskWhere && document->file() != juce::File()) return write (document->file(), afterward);

    const auto suggestion = document->file() != juce::File() ? document->file().withFileExtension (projectfile::extension)
                                                             : ui::LastFolders::get().of (ui::LastFolders::Kind::songs).getChildFile (document->name() + projectfile::extension);
    fileDialog.save ("Save project", ui::LastFolders::Kind::songs, suggestion, "*" + juce::String (projectfile::extension), [this, afterward] (const juce::File& file)
    {
        // Adds the extension rather than replacing one: "Beat 1.2" is a whole name.
        write (file.hasFileExtension (projectfile::extension) ? file : file.getSiblingFile (file.getFileName() + projectfile::extension), afterward);
    });
}

void MainWindow::write (const juce::File& file, const std::function<void()>& afterward)
{
    document->save (file, files, [this, file, afterward] (const Result<juce::String>& result)
    {
        if (! result) return view()->say (ui::toJuce (result.error().message), true);
        recentSongs.add (file);
        updateTitle();
        allowSampleFolders();
        autosave->documentSaved();
        view()->say (result->isEmpty() ? "Saved " + file.getFileName() : *result, result->isNotEmpty());
        if (afterward) afterward();
    });
}

//==============================================================================
/** Asks about a plugin that crashed the program before the song that would load it again, and then about one copy at
    a time, newest first. */
void MainWindow::offerRecovery()
{
    if (! crashedPlugins.empty())
    {
        const auto plugin = crashedPlugins.back();
        const auto answer = [this, plugin] (bool shouldUse)
        {
            if (! shouldUse) for (auto& d : plugin.plugins) plugins::PluginLibrary::of (engine).refuse (d);
            crashedPlugins.pop_back();
            offerRecovery();
        };

        std::vector<ui::NoticeBar::Choice> choices { { "Keep using it", [answer] { answer (true); } } };
        if (! plugin.plugins.empty()) choices.push_back ({ "Stop using it", [answer] { answer (false); } });
        return view()->question().show (plugin.name + " crashed SpritzDAW", std::move (choices));
    }

    const auto copies = recovery.leftBehind();
    if (copies.empty() || isRecoveryPostponed) return view()->question().hide();

    const auto copy = copies.front();
    const auto time = copy.time.formatted (copy.time.formatted ("%Y%j") == juce::Time::getCurrentTime().formatted ("%Y%j") ? "%H:%M" : "%Y-%m-%d %H:%M");
    auto text = copy.name + " has unsaved changes from " + time + ", when the application stopped unexpectedly";
    if (copies.size() > 1) text << ". " << (int) (copies.size() - 1) << (copies.size() == 2 ? " more project after this one" : " more projects after this one");

    view()->question().show (text, { { "Recover", [this, copy] { afterSavingChanges ([this, copy] { recover (copy); }); } },
                                     { "Delete the copy", [this, copy] { recovery.remove (copy); offerRecovery(); } },
                                     { "Later", [this] { isRecoveryPostponed = true; offerRecovery(); } } });
}

void MainWindow::recover (const Recovery::Copy& offered)
{
    juce::ValueTree history;
    auto project = projectfile::open (engine, offered.file, &history);
    if (! project) return view()->say (ui::toJuce (project.error().message), true);
    const auto copy = recovery.take (offered);
    if (! copy) return view()->say (ui::toJuce (copy.error().message), true);

    show (std::make_unique<Document> (std::move (*project), Document::Origin { copy->original, copy->name, true, history }, nextRevision()), *copy);
    view()->say ("Recovered " + copy->name + ". Save it to keep it", false);
    reportWhatIsMissing();
}

void MainWindow::afterSavingChanges (std::function<void()> next)
{
    if (! document->hasChanges()) return next();

    const auto options = juce::MessageBoxOptions()
        .withIconType (juce::MessageBoxIconType::NoIcon)
        .withTitle ("Save changes to " + document->name() + "?")
        .withMessage ("Changes since the last save will be lost otherwise.")
        .withButton ("Save", 1)
        .withButton ("Don't save", 2)
        .withButton ("Cancel", 0)
        .withAssociatedComponent (this);

    question = juce::AlertWindow::showScopedAsync (options, [this, next = std::move (next)] (int answer)
    {
        if (answer == 1) save (false, next);
        if (answer == 2) next();
    });
}
}
