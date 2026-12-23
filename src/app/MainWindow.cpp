#include "MainWindow.h"
#include "engine/Backups.h"
#include "engine/ProjectFile.h"
#include "ui/shell/ExportPanel.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace daw::app
{
namespace
{
const juce::String filePattern = juce::String ("*") + projectfile::extension;
constexpr const char* placeSetting = "windowPlace";
constexpr const char* autosaveSetting = "autosaveSeconds";

juce::File recoveryFolder (const juce::PropertiesFile& settings)     { return settings.getFile().getSiblingFile ("Recovery"); }
}

MainWindow::MainWindow (te::Engine& e, juce::PropertiesFile& s)
    : DocumentWindow ("AINativeDAW", ui::colour::edge, DocumentWindow::allButtons), engine (e), settings (s), recovery (recoveryFolder (s), files)
{
    setUsingNativeTitleBar (true);
    setResizable (true, false);
    show (std::make_unique<Document> (engine));

    // A place from last time may be on a display that is gone; JUCE moves the window back then.
    if (! restoreWindowStateFromString (settings.getValue (placeSetting)))
    {
        const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        const auto screen = display != nullptr ? display->userBounds.getSmallestIntegerContainer() : juce::Rectangle<int> (1600, 1000);
        centreWithSize (juce::jmin (1600, screen.getWidth()), juce::jmin (1000, screen.getHeight() - 30));
    }

    setResizeLimits (1100, 700, 16000, 16000);
    setVisible (true);

    if (const auto status = agents.start(); ! status)
        view()->say ("Agents can't connect: " + ui::toJuce (status.error().message), true);
}

MainWindow::~MainWindow()
{
    settings.setValue (placeSetting, getWindowStateAsString());
    if (document != nullptr) document->session().removeListener (this);
    clearContentComponent();
    agents.close();
    autosave.reset();
}

void MainWindow::show (std::unique_ptr<Document> next, std::optional<Recovery::Copy> recoveredFrom)
{
    if (document != nullptr) document->session().removeListener (this);
    clearContentComponent();
    agents.close();

    exportWindow.reset();                               // its ranges are of the old project
    if (autosave != nullptr) autosave->discard();       // whoever wanted to keep the work has saved it by now
    autosave.reset();
    document = std::move (next);
    autosave = std::make_unique<Autosave> (*document, recovery, std::move (recoveredFrom));
    autosave->setInterval (settings.getIntValue (autosaveSetting, Autosave::usualInterval));
    autosave->onProblem = [this] (const juce::String& text) { view()->say (text, true); };
    agents.open (document->session());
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
    setContentOwned (new ui::MainView (document->session(), document->transport(), std::move (host)), false);
    if (hasKeyboardFocus (false)) view()->takeFocus();
    updateTitle();
    offerRecovery();
}

/** Agents may use the samples that are kept with the project. */
void MainWindow::allowSampleFolders()
{
    std::vector<juce::File> folders;
    if (document->file() != juce::File()) folders.push_back (document->file().getParentDirectory());
    agents.setSampleFolders (std::move (folders));
}

void MainWindow::updateTitle()
{
    setName (document->name() + (document->hasChanges() ? " (edited)" : "") + " - AINativeDAW");
}

//==============================================================================
void MainWindow::perform (ui::Action a)
{
    switch (a)
    {
        case ui::Action::newProject:    return afterSavingChanges ([this] { show (std::make_unique<Document> (engine, nextRevision())); });
        case ui::Action::openProject:   return afterSavingChanges ([this] { chooseFileToOpen(); });
        case ui::Action::save:          return save (false);
        case ui::Action::saveAs:        return save (true);
        case ui::Action::quit:          return quit();

        case ui::Action::collectFiles:
            // The project needs a folder before anything can be copied there.
            if (document->file() == juce::File()) return save (true, [this] { collectFiles(); });
            return collectFiles();

        case ui::Action::exportAudio:   return showExport();
        case ui::Action::audioSettings: return showAudioSettings();
        default:                        return;
    }
}

void MainWindow::showAudioSettings()
{
    auto selector = std::make_unique<juce::AudioDeviceSelectorComponent> (engine.getDeviceManager().deviceManager, 0, 2, 2, 2, true, false, true, false);
    selector->setSize (520, 420);
    audioSettings = std::make_unique<ToolWindow> ("Audio settings", std::move (selector), this, [this] { audioSettings.reset(); });
}

void MainWindow::showExport()
{
    if (exportWindow != nullptr) return exportWindow->toFront (true);

    // The folder of the last export stays, but the name follows the project.
    const auto folder = exportOptions.file != juce::File() ? exportOptions.file.getParentDirectory()
                      : document->file() != juce::File()  ? document->file().getParentDirectory()
                                                          : juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    const auto extension = exportOptions.file != juce::File() ? exportOptions.file.getFileExtension() : juce::String (".wav");
    exportOptions.file = folder.getChildFile (document->name() + extension);

    ui::ExportPanel::Host host;
    host.start = [this] (const ExportOptions& options)
    {
        exportOptions = options;
        return exporter.start (document->session().project(), options);
    };
    host.chooseFile = [this] (const juce::File& suggestion, std::function<void (juce::File)> chosen) { fileDialog.save ("Export to", suggestion, "*.wav;*.aiff;*.aif;*.flac", std::move (chosen)); };
    host.close = [this] { exportWindow->closeButtonPressed(); };

    auto ranges = ui::ExportPanel::rangesIn (view()->state(), view()->song().selectedRange());
    const int usual = view()->song().selectedRange() ? (int) ranges.size() - 1 : 0;
    exportWindow = std::make_unique<ToolWindow> ("Export", std::make_unique<ui::ExportPanel> (exporter, std::move (host), exportOptions, std::move (ranges), usual),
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
    auto project = projectfile::open (engine, file);
    if (! project) return view()->say (ui::toJuce (project.error().message), true);

    // Saving an old version should ask where, rather than replace the project or the backup.
    Document::Origin origin { file };
    if (backups::isBackup (file)) origin = { {}, file.getFileNameWithoutExtension(), true };
    show (std::make_unique<Document> (std::move (*project), origin, nextRevision()));
    reportMissingFiles();
}

void MainWindow::reportMissingFiles()
{
    if (const auto missing = projectfile::missingFiles (document->session().project()); ! missing.empty())
        view()->say (missing.front().getFileName() + (missing.size() == 1 ? " is missing" : " and " + juce::String (missing.size() - 1) + " more files are missing"), true);
}

void MainWindow::chooseFileToOpen()
{
    fileDialog.open ("Open project", document->file(), filePattern, [this] (const juce::File& file) { open (file); });
}

void MainWindow::save (bool shouldAskWhere, std::function<void()> afterwards)
{
    if (! shouldAskWhere && document->file() != juce::File()) return write (document->file(), afterwards);

    const auto suggestion = document->file() != juce::File() ? document->file()
                                                             : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (document->name() + projectfile::extension);
    fileDialog.save ("Save project", suggestion, filePattern, [this, afterwards] (const juce::File& file)
    {
        // Adds the extension rather than replacing one: "Beat 1.2" is a whole name.
        write (file.hasFileExtension (projectfile::extension) ? file : file.getSiblingFile (file.getFileName() + projectfile::extension), afterwards);
    });
}

void MainWindow::write (const juce::File& file, const std::function<void()>& afterwards)
{
    document->save (file, files, [this, file, afterwards] (const Result<juce::String>& result)
    {
        if (! result) return view()->say (ui::toJuce (result.error().message), true);
        updateTitle();
        allowSampleFolders();
        autosave->documentSaved();
        view()->say (result->isEmpty() ? "Saved " + file.getFileName() : *result, result->isNotEmpty());
        if (afterwards) afterwards();
    });
}

//==============================================================================
/** Asks about one copy at a time, newest first. */
void MainWindow::offerRecovery()
{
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
    auto project = projectfile::open (engine, offered.file);
    if (! project) return view()->say (ui::toJuce (project.error().message), true);
    const auto copy = recovery.take (offered);
    if (! copy) return view()->say (ui::toJuce (copy.error().message), true);

    show (std::make_unique<Document> (std::move (*project), Document::Origin { copy->original, copy->name, true }, nextRevision()), *copy);
    view()->say ("Recovered " + copy->name + ". Save it to keep it", false);
    reportMissingFiles();
}

void MainWindow::collectFiles()
{
    const auto folder = document->file().getParentDirectory();
    const auto files = filesOutside (document->session().project(), folder);
    if (files.empty()) return view()->say ("All audio is in the project's folder already", false);
    view()->say ("Copying " + juce::String (files.size()) + (files.size() == 1 ? " file" : " files"), false);

    juce::Thread::launch ([window = SafePointer (this), files, folder, project = document.get()]
    {
        auto copies = copyFiles (files, folder.getChildFile ("Samples"));

        // Another project may have been opened meanwhile, which these copies aren't for.
        juce::MessageManager::callAsync ([window, project, copies = std::move (copies)]
        {
            if (window != nullptr && window->document.get() == project) window->useCopies (copies);
        });
    });
}

void MainWindow::useCopies (const Result<std::vector<Replacement>>& copies)
{
    if (! copies) return view()->say (ui::toJuce (copies.error().message), true);
    commands::Session::ScriptOptions options;
    options.label = "Copy audio into project folder";

    if (const auto script = commands::scriptToReplace (document->session().project(), *copies); ! script.empty())
        if (const auto done = document->session().run (script, options); ! done) return view()->say (ui::toJuce (done.error().message), true);

    write (document->file(), [this] { view()->say ("The project's audio is in its Samples folder", false); });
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
