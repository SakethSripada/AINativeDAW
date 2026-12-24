#include "MainWindow.h"
#include "engine/ProjectFile.h"

/** The sounds that the main window's project and browser use. */
namespace daw::app
{
namespace
{
constexpr const char* foldersSetting = "soundFolders";
constexpr const char* browserSetting = "browser";
}

void MainWindow::collectFiles()
{
    const auto folder = document->file().getParentDirectory();
    const auto files = filesOutside (document->session().project(), folder);
    if (files.empty()) return view()->say ("All audio is in the project's folder already", false);
    view()->say ("Copying " + juce::String (files.size()) + (files.size() == 1 ? " file" : " files"), false);

    // Another project may be open by the time they are done, which these copies aren't for.
    const auto copies = std::make_shared<std::vector<Replacement>>();
    soundFiles.run ([copies, files, folder]() -> Status
    {
        auto done = copyFiles (files, folder.getChildFile ("Samples"));
        if (! done) return done.error();
        *copies = std::move (*done);
        return Ok {};
    },
    [this, copies, project = document.get()] (const Status& status)
    {
        if (document.get() != project) return;
        if (status) useCopies (*copies);
        else        view()->say (ui::toJuce (status.error().message), true);
    });
}

void MainWindow::useCopies (const std::vector<Replacement>& copies)
{
    commands::Session::ScriptOptions options;
    options.label = "Copy audio into project folder";

    if (const auto script = commands::scriptToReplace (document->session().project(), copies); ! script.empty())
        if (const auto done = document->session().run (script, options); ! done) return view()->say (ui::toJuce (done.error().message), true);

    write (document->file(), [this] { view()->say ("The project's audio is in its Samples folder", false); });
}

//==============================================================================
void MainWindow::locateFiles()
{
    const auto missing = projectfile::missingFiles (document->session().project());
    if (missing.empty()) return view()->say ("No files are missing", false);

    fileDialog.chooseFolder ("Find " + missing.front().getFileName() + (missing.size() > 1 ? " and the others" : ""), document->file().getParentDirectory(), [this, missing] (const juce::File& folder)
    {
        view()->say ("Looking in " + folder.getFileName(), false);

        const auto found = std::make_shared<std::vector<Replacement>>();
        soundFiles.run ([this, found, missing, folder]() -> Status
        {
            *found = findFiles (missing, folder, [this] { return isClosing.load(); });
            return Ok {};
        },
        [this, found, project = document.get()] (const Status&) { if (document.get() == project) useLocated (*found); });
    });
}

void MainWindow::useLocated (const std::vector<Replacement>& found)
{
    if (found.empty()) return view()->say ("None of the missing files are in that folder", true);
    commands::Session::ScriptOptions options;
    options.label = "Locate missing files";
    if (const auto done = document->session().run (commands::scriptToReplace (document->session().project(), found), options); ! done)
        return view()->say (ui::toJuce (done.error().message), true);

    const auto left = projectfile::missingFiles (document->session().project()).size();
    view()->say (left == 0 ? juce::String ("All files were found") : juce::String (left) + (left == 1 ? " file is still missing" : " files are still missing"), left > 0);
}

//==============================================================================
void MainWindow::chooseSoundFolder (std::function<void (juce::File)> chosen)
{
    // Not every Linux home has a music folder.
    const auto music = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    fileDialog.chooseFolder ("Add a folder of sounds", music.isDirectory() ? music : juce::File::getSpecialLocation (juce::File::userHomeDirectory), std::move (chosen));
}

void MainWindow::loadBrowser()
{
    if (const auto saved = juce::JSON::parse (settingsFile.getValue (browserSetting)); saved.isObject())
    {
        browser.isOpen = saved.getProperty ("open", true);
        browser.width = juce::jlimit (ui::LibraryView::narrowest, ui::LibraryView::widest, (int) saved.getProperty ("width", ui::LibraryView::usualWidth));
        browser.preview.isSynced = saved.getProperty ("sync", true);
        browser.preview.volume = saved.getProperty ("volume", browser.preview.volume);
        browser.lastPlace = saved.getProperty ("lastKind", {}).toString().toStdString();
        browser.addsPhrase = saved.getProperty ("addsExample", false);
        keptSounds.read (saved.getProperty ("kept", {}).toString());
    }

    std::vector<library::SoundLibrary::Folder> folders;
    if (const auto saved = settingsFile.getXmlValue (foldersSetting))
        for (auto* folder : saved->getChildIterator())
            if (const auto path = folder->getStringAttribute ("path"); juce::File::isAbsolutePath (path))
                folders.push_back ({ juce::File (path), folder->getBoolAttribute ("agents") });

    sounds.setFolders (std::move (folders));
}

void MainWindow::saveBrowser()
{
    auto saved = std::make_unique<juce::DynamicObject>();
    saved->setProperty ("open", browser.isOpen);
    saved->setProperty ("width", browser.width);
    saved->setProperty ("sync", browser.preview.isSynced);
    saved->setProperty ("volume", browser.preview.volume);
    saved->setProperty ("lastKind", ui::toJuce (browser.lastPlace));
    saved->setProperty ("addsExample", browser.addsPhrase);
    saved->setProperty ("kept", keptSounds.toText());
    settingsFile.setValue (browserSetting, juce::JSON::toString (juce::var (saved.release()), true));
}

void MainWindow::soundsChanged()
{
    juce::XmlElement folders ("folders");

    for (auto& f : sounds.folders())
    {
        auto* folder = folders.createNewChildElement ("folder");
        folder->setAttribute ("path", f.file.getFullPathName());
        folder->setAttribute ("agents", f.mayAgentsUse);
    }

    settingsFile.setValue (foldersSetting, &folders);
    allowSampleFolders();
}
}
