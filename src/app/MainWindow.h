#pragma once

#include "Autosave.h"
#include "Document.h"
#include "FileDialog.h"
#include "SettingsStore.h"
#include "ToolWindow.h"
#include "engine/Exporter.h"
#include "mcp/AgentAccess.h"
#include "ui/shell/MainView.h"

namespace daw::app
{
/** The main window. It shows one project and replaces it when another is opened. */
class MainWindow final : public juce::DocumentWindow, private commands::Session::Listener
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
    juce::PropertiesFile& settingsFile;
    ui::Settings settings;
    FileWorker files;
    Recovery recovery;
    std::unique_ptr<Document> document;
    std::unique_ptr<Autosave> autosave;
    Exporter exporter;
    mcp::AgentAccess agents { exporter };               // after the document, which must outlive it
    bool isRecoveryPostponed = false;                   // until the next start
    std::optional<Error> connectionProblem;             // why agents can't connect
    std::unique_ptr<ToolWindow> settingsWindow, exportWindow;
    ExportOptions exportOptions;                        // as last used
    FileDialog fileDialog;
    juce::ScopedMessageBox question;

    ui::MainView* view() const                          { return static_cast<ui::MainView*> (getContentComponent()); }
    void show (std::unique_ptr<Document>, std::optional<Recovery::Copy> recoveredFrom = {});
    void offerRecovery();
    void reportMissingFiles();
    void recover (const Recovery::Copy&);
    int nextRevision() const                            { return document->session().revision() + 1; }
    void allowSampleFolders();
    void perform (ui::Action);
    void showSettings();
    void applySettings (const ui::Settings&);
    void letAgentsConnect (bool);
    void showExport();
    void chooseFileToOpen();
    void save (bool shouldAskWhere, std::function<void()> afterwards = {});
    void write (const juce::File&, const std::function<void()>& afterwards);
    void afterSavingChanges (std::function<void()>);
    void updateTitle();
    void projectChanged (const commands::Step&) override    { updateTitle(); }
};
}
