#include "MainWindow.h"
#include "engine/ProjectFile.h"

namespace daw::app
{
namespace
{
const juce::String filePattern = juce::String ("*") + projectfile::extension;
constexpr const char* placeSetting = "windowPlace";
}

MainWindow::MainWindow (te::Engine& e, juce::PropertiesFile& s)
    : DocumentWindow ("AINativeDAW", ui::colour::edge, DocumentWindow::allButtons), engine (e), settings (s)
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
}

void MainWindow::show (std::unique_ptr<Document> next)
{
    if (document != nullptr) document->session().removeListener (this);
    clearContentComponent();
    agents.close();
    document = std::move (next);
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
    setContentOwned (new ui::MainView (document->session(), document->transport(), std::move (host)), false);
    updateTitle();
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

        case ui::Action::audioSettings:
            audioSettings = std::make_unique<AudioSettings> (engine.getDeviceManager().deviceManager, this);
            audioSettings->onClose = [this] { audioSettings.reset(); };
            return;

        default: return;
    }
}

void MainWindow::quit()
{
    afterSavingChanges ([] { juce::JUCEApplication::quit(); });
}

void MainWindow::open (const juce::File& file)
{
    auto project = projectfile::open (engine, file);
    if (! project) return view()->say (ui::toJuce (project.error().message), true);
    show (std::make_unique<Document> (std::move (*project), file, nextRevision()));

    if (const auto missing = projectfile::missingFiles (document->session().project()); ! missing.empty())
        view()->say (missing.front().getFileName() + (missing.size() == 1 ? " is missing" : " and " + juce::String (missing.size() - 1) + " more files are missing"), true);
}

void MainWindow::chooseFileToOpen()
{
    chooser = std::make_unique<juce::FileChooser> ("Open project", document->file(), filePattern);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
    {
        if (c.getResult() != juce::File()) open (c.getResult());
    });
}

void MainWindow::save (bool shouldAskWhere, std::function<void()> afterwards)
{
    if (! shouldAskWhere && document->file() != juce::File()) return write (document->file(), afterwards);
    const auto suggestion = document->file() != juce::File() ? document->file()
                                                             : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (document->name() + projectfile::extension);
    chooser = std::make_unique<juce::FileChooser> ("Save project", suggestion, filePattern);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, afterwards] (const juce::FileChooser& c)
    {
        if (c.getResult() != juce::File()) write (c.getResult().withFileExtension (projectfile::extension), afterwards);
    });
}

void MainWindow::write (const juce::File& file, const std::function<void()>& afterwards)
{
    if (const auto status = document->save (file); ! status) return view()->say (ui::toJuce (status.error().message), true);
    updateTitle();
    allowSampleFolders();
    view()->say ("Saved " + file.getFileName(), false);
    if (afterwards) afterwards();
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

void MainWindow::useCopies (const Result<std::vector<CopiedFile>>& copies)
{
    if (! copies) return view()->say (ui::toJuce (copies.error().message), true);
    commands::Session::ScriptOptions options;
    options.label = "Copy audio into project folder";

    if (const auto script = scriptToUse (document->session().project(), *copies); ! script.empty())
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
