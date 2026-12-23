#pragma once

#include "Autosave.h"
#include "CollectFiles.h"
#include "Document.h"
#include "FileDialog.h"
#include "ToolWindow.h"
#include "engine/Exporter.h"
#include "mcp/AgentAccess.h"
#include "ui/shell/MainView.h"

namespace daw::app
{
/** The main window. It shows one project and replaces it when another is opened. */
class MainWindow final : public juce::DocumentWindow, private commands::Session::Listener, private library::SoundLibrary::Listener
{
public:
    MainWindow (te::Engine&, juce::PropertiesFile&);
    ~MainWindow() override;

    void open (const juce::File&);
    void closeButtonPressed() override                  { quit(); }

    /** Shortcuts only reach what is inside the view, but the system gives the focus to the window. */
    void focusGained (FocusChangeType) override         { if (view() != nullptr) view()->takeFocus(); }

    /** Quits, once unsaved work has been dealt with. */
    void quit();

private:
    te::Engine& engine;
    juce::PropertiesFile& settings;
    FileWorker files;
    Recovery recovery;
    std::unique_ptr<Document> document;
    std::unique_ptr<Autosave> autosave;
    Exporter exporter;
    mcp::AgentAccess agents { exporter };               // after the document, which must outlive it
    bool isRecoveryPostponed = false;                   // until the next start
    std::unique_ptr<ToolWindow> audioSettings, exportWindow;
    ExportOptions exportOptions;                        // as last used
    FileDialog fileDialog;
    library::SoundLibrary sounds;
    SoundPlayer player;
    ui::BrowserView::State browser;
    juce::ScopedMessageBox question;

    ui::MainView* view() const                          { return static_cast<ui::MainView*> (getContentComponent()); }
    void show (std::unique_ptr<Document>, std::optional<Recovery::Copy> recoveredFrom = {});
    void offerRecovery();
    void reportMissingFiles();
    void recover (const Recovery::Copy&);
    int nextRevision() const                            { return document->session().revision() + 1; }
    void allowSampleFolders();
    void perform (ui::Action);
    void showAudioSettings();
    void showExport();
    void chooseFileToOpen();
    void save (bool shouldAskWhere, std::function<void()> afterwards = {});
    void write (const juce::File&, const std::function<void()>& afterwards);
    void afterSavingChanges (std::function<void()>);
    void collectFiles();
    void useCopies (const Result<std::vector<Replacement>>&);
    void locateFiles();
    void useLocated (const std::vector<Replacement>&);
    void chooseSoundFolder (std::function<void (juce::File)> chosen);
    void loadBrowser();
    void saveBrowser();
    void soundsChanged() override;
    void updateTitle();
    void projectChanged (const commands::Step&) override    { updateTitle(); }
};
}
