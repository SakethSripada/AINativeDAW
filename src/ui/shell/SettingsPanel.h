#pragma once

#include "base/Result.h"
#include "ui/controls/CheckBox.h"
#include "ui/controls/Choice.h"
#include "ui/controls/Form.h"
#include "ui/shell/AgentSetup.h"
#include "ui/support/Motion.h"

namespace daw::ui
{
/** What the user chose for every project. */
struct Settings
{
    int autosaveSeconds = 60;
    bool agentsMayConnect = true;
    bool agentsMayApply = true;                 // or else they can only propose
    std::vector<juce::File> sampleFolders;      // that agents may load files from, besides the project's own
    std::vector<juce::File> exportFolders;      // that agents may write audio files to
    bool staysWhereStopped = false;             // or else the playhead goes back to where playback began
    motion::Setting motion = motion::Setting::system;

    bool operator== (const Settings&) const = default;
};

/** Folders with a button to remove each and one to add more. */
class FolderList final : public juce::Component
{
public:
    static constexpr int rowHeight = 22, height = 4 * rowHeight + 4;

    explicit FolderList (const juce::String& emptyText);

    std::function<void()> onAdd;
    std::function<void()> onChange;

    const std::vector<juce::File>& folders() const      { return list; }
    void setFolders (std::vector<juce::File>);          // reports nothing
    void add (const juce::File&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Rows final : juce::Component, juce::SettableTooltipClient
    {
        explicit Rows (FolderList& f) : owner (f) {}
        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override       { hovered = -1; repaint(); }
        void mouseUp (const juce::MouseEvent&) override;

        FolderList& owner;
        int hovered = -1;
    };

    std::vector<juce::File> list;
    juce::String emptyText;
    Rows rows { *this };
    juce::Viewport view;
    Button addButton { "Add a folder", Icon::plus, "Add folder", Button::Face::solid };

    void update();
};

/** The settings window: sound, agents, and the rest. Every choice takes effect at once. */
class SettingsPanel final : public juce::Component, private juce::Timer
{
public:
    struct Host
    {
        std::function<void (const Settings&)> changed;
        std::function<void (std::function<void (juce::File)>)> chooseFolder;

        /** The names of the agents that are connected, or why none can. */
        std::function<Result<std::vector<std::string>>()> agents;
        juce::File bridge {};           // the program that an agent's one starts to get here
    };

    enum Page { audio, agents, general };

    /** The page of the sound card is made by the application, which has the engine. */
    SettingsPanel (const Settings&, Host, std::unique_ptr<juce::Component> devicePage);

    void showPage (Page);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    Settings settings;
    Host host;

    Segmented pages;
    std::unique_ptr<juce::Component> devices;
    Form agentForm, generalForm;
    CheckBox connect { "Let agents on this computer connect" };
    AgentSetup setup;
    Segmented permission, afterStop;
    FolderList samples, exports;
    Dropdown autosave { "Save a recovery copy" }, movement { "Motion" };
    int connectRow = 0, permissionRow = 0;

    void changed();
    void updateNotes();
    void timerCallback() override               { updateNotes(); }
};
}
