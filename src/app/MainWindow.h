#pragma once

#include "AudioSettings.h"
#include "CollectFiles.h"
#include "Document.h"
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

    /** Quits, once unsaved work has been dealt with. */
    void quit();

private:
    te::Engine& engine;
    juce::PropertiesFile& settings;
    std::unique_ptr<Document> document;
    mcp::AgentAccess agents;                            // after the document, which must outlive it
    std::unique_ptr<AudioSettings> audioSettings;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::ScopedMessageBox question;

    ui::MainView* view() const                          { return static_cast<ui::MainView*> (getContentComponent()); }
    void show (std::unique_ptr<Document>);
    int nextRevision() const                            { return document->session().revision() + 1; }
    void allowSampleFolders();
    void perform (ui::Action);
    void chooseFileToOpen();
    void save (bool shouldAskWhere, std::function<void()> afterwards = {});
    void write (const juce::File&, const std::function<void()>& afterwards);
    void afterSavingChanges (std::function<void()>);
    void collectFiles();
    void useCopies (const Result<std::vector<CopiedFile>>&);
    void updateTitle();
    void projectChanged (const commands::Step&) override    { updateTitle(); }
};
}
