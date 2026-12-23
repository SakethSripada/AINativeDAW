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

//==============================================================================
void MainWindow::locateFiles()
{
    const auto missing = projectfile::missingFiles (document->session().project());
    if (missing.empty()) return view()->say ("No files are missing", false);

    fileDialog.chooseFolder ("Find " + missing.front().getFileName() + (missing.size() > 1 ? " and the others" : ""), missing.front(), [this, missing] (const juce::File& folder)
    {
        view()->say ("Looking in " + folder.getFileName(), false);

        juce::Thread::launch ([window = SafePointer (this), missing, folder, project = document.get()]
        {
            auto found = findFiles (missing, folder);
            juce::MessageManager::callAsync ([window, project, found = std::move (found)]
            {
                if (window != nullptr && window->document.get() == project) window->useLocated (found);
            });
        });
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
    if (const auto saved = juce::JSON::parse (settings.getValue (browserSetting)); saved.isObject())
    {
        browser.isOpen = saved.getProperty ("open", true);
        browser.width = juce::jlimit (ui::BrowserView::narrowest, ui::BrowserView::widest, (int) saved.getProperty ("width", ui::BrowserView::usualWidth));
        browser.preview.isSynced = saved.getProperty ("sync", true);
        browser.preview.volume = saved.getProperty ("volume", browser.preview.volume);
    }

    std::vector<library::SoundLibrary::Folder> folders;
    if (const auto saved = settings.getXmlValue (foldersSetting))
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
    settings.setValue (browserSetting, juce::JSON::toString (juce::var (saved.release()), true));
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

    settings.setValue (foldersSetting, &folders);
    allowSampleFolders();
}
}
