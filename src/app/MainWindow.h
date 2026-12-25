#pragma once

#include "Autosave.h"
#include "CollectFiles.h"
#include "Document.h"
#include "RecentSongs.h"
#include "SettingsStore.h"
#include "ToolWindow.h"
#include "engine/Exporter.h"
#include "commands/Templates.h"
#include "mcp/AgentAccess.h"
#include "plugins/PluginLibrary.h"
#include "ui/shell/MainView.h"
#include "ui/support/FileDialog.h"

namespace daw::app
{
/** The main window. It shows one project and replaces it when another is opened. */
class MainWindow final : public juce::DocumentWindow, private commands::Session::Listener, private library::SoundLibrary::Listener
{
public:
    MainWindow (te::Engine&, juce::PropertiesFile&);
    ~MainWindow() override;

    void open (const juce::File&);
    void openInstead (const juce::File&);               // of the project that is open, once its changes are dealt with
    void closeButtonPressed() override                  { quit(); }

    /** Shortcuts only reach what is inside the view, but the system gives the focus to the window. */
    void focusGained (FocusChangeType) override         { if (view() != nullptr) view()->takeFocus(); }

    /** The system's own setting for motion may have changed while another program was in front. */
    void activeWindowStatusChanged() override           { DocumentWindow::activeWindowStatusChanged(); ui::motion::apply (settings.motion); }

    void moved() override;
    void resized() override;

    /** Quits, once unsaved work has been dealt with. */
    void quit();

private:
    te::Engine& engine;
    juce::PropertiesFile& settingsFile;
    ui::Settings settings;
    FileWorker files;
    Recovery recovery;
    Templates templates;
    RecentSongs recentSongs;
    std::unique_ptr<Document> document;
    std::unique_ptr<Autosave> autosave;
    Exporter exporter;
    mcp::AgentAccess agents { exporter };               // after the document, which must outlive it
    std::vector<plugins::PluginLibrary::Crashed> crashedPlugins;   // that nobody has decided about yet
    bool isRecoveryPostponed = false;                   // until the next start
    std::optional<Error> connectionProblem;             // why agents can't connect
    std::unique_ptr<ToolWindow> settingsWindow, exportWindow, creditsWindow, shortcutsWindow, aboutWindow;
    ExportOptions exportOptions;                        // as last used
    ui::FileDialog fileDialog;
    std::atomic<bool> isClosing { false };              // stops a search through folders
    FileWorker soundFiles;                              // apart from the project's own files, because it can take long
    library::SoundLibrary sounds;
    ui::MadePhrases phrases;                            // which the player reads from
    SoundPlayer player;
    library::KeptSounds keptSounds;
    ui::LibraryView::State browser;
    ui::Layouts layouts;
    bool isPlaced = false;                              // after the start, when a place is worth keeping
    juce::ScopedMessageBox question;

    ui::MainView* view() const                          { return static_cast<ui::MainView*> (getContentComponent()); }
    void show (std::unique_ptr<Document>, std::optional<Recovery::Copy> recoveredFrom = {});
    void offerRecovery();
    void reportWhatIsMissing();
    void recover (const Recovery::Copy&);
    int nextRevision() const                            { return document->session().revision() + 1; }
    void allowSampleFolders();
    void perform (ui::Action);
    void showSettings();
    void applySettings (const ui::Settings&);
    void letAgentsConnect (bool);
    void showExport();
    void showCredits();
    void showAbout();
    void showIcon();
    void setSystemMenu (bool isShown);
    void showShortcuts();
    void exportMidi();
    juce::File exportFolder() const;
    void chooseFileToOpen();
    void save (bool shouldAskWhere, std::function<void()> afterward = {});
    void write (const juce::File&, const std::function<void()>& afterward);
    void afterSavingChanges (std::function<void()>);
    void startFrom (const juce::String& templateName);
    void saveAsTemplate();
    void openDemo();
    void collectFiles();
    void useCopies (const std::vector<Replacement>&);
    void locateFiles();
    void useLocated (const std::vector<Replacement>&);
    void chooseSoundFolder (std::function<void (juce::File)> chosen);
    void keepPlace();
    void loadBrowser();
    void saveBrowser();
    void soundsChanged() override;
    void updateTitle();
    void projectChanged (const commands::Step&) override    { updateTitle(); }
};
}
