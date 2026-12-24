#include "SettingsPanel.h"
#include "ui/support/Workspace.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr int margin = 16, panelWidth = 560, panelHeight = 500;
}

//==============================================================================
FolderList::FolderList (const juce::String& text) : emptyText (text)
{
    addAndMakeVisible (view);
    addAndMakeVisible (addButton);
    view.setViewedComponent (&rows, false);
    view.setScrollBarsShown (true, false);
    view.setScrollBarThickness (8);
    addButton.onClick = [this] { if (onAdd) onAdd(); };
}

void FolderList::setFolders (std::vector<juce::File> folders)
{
    list = std::move (folders);
    update();
}

void FolderList::add (const juce::File& folder)
{
    if (std::find (list.begin(), list.end(), folder) != list.end()) return;
    list.push_back (folder);
    update();
    if (onChange) onChange();
}

void FolderList::update()
{
    rows.setSize (view.getMaximumVisibleWidth(), (int) list.size() * rowHeight);
    rows.repaint();
    repaint();
}

void FolderList::paint (juce::Graphics& g)
{
    drawSunk (g, view.getBounds().expanded (1).toFloat(), size::radiusControl);
    if (! list.empty()) return;
    g.setColour (colour::text3);
    drawText (g, emptyText, TextStyle::body, view.getBounds().withHeight (rowHeight).reduced (8, 0));
}

void FolderList::resized()
{
    auto area = getLocalBounds();
    addButton.setBounds (area.removeFromRight (addButton.idealWidth()).withHeight (size::controlHeight));
    view.setBounds (area.withTrimmedRight (8).reduced (1));
    update();
}

void FolderList::Rows::paint (juce::Graphics& g)
{
    for (int i = 0; i < (int) owner.list.size(); ++i)
    {
        auto row = juce::Rectangle<int> (0, i * rowHeight, getWidth(), rowHeight);
        const auto cross = row.removeFromRight (rowHeight);
        const auto& folder = owner.list[(std::size_t) i];
        const bool exists = folder.isDirectory();
        g.setColour (exists ? colour::text : colour::text3);
        drawText (g, folder.getFullPathName() + (exists ? "" : " (missing)"), TextStyle::body, row.withTrimmedLeft (8));
        g.setColour (hovered == i ? colour::text : colour::text3);
        drawIcon (g, Icon::cross, cross.toFloat(), 11.0f);
    }
}

void FolderList::Rows::mouseMove (const juce::MouseEvent& e)
{
    const int index = e.y / rowHeight;
    const bool isRow = index >= 0 && index < (int) owner.list.size();
    hovered = isRow && e.x >= getWidth() - rowHeight ? index : -1;
    setTooltip (hovered >= 0 ? juce::String ("Remove") : isRow ? owner.list[(std::size_t) index].getFullPathName() : juce::String());
    repaint();
}

void FolderList::Rows::mouseUp (const juce::MouseEvent& e)
{
    mouseMove (e);
    if (hovered < 0 || ! e.mouseWasClicked()) return;
    owner.list.erase (owner.list.begin() + hovered);
    hovered = -1;
    owner.update();
    if (owner.onChange) owner.onChange();
}

//==============================================================================
SettingsPanel::SettingsPanel (const Settings& s, Host h, std::unique_ptr<juce::Component> devicePage)
    : settings (s), host (std::move (h)),
      pages ("Settings", { { Icon::none, "Audio", "Audio and MIDI devices" }, { Icon::none, "Agents", "What agents may do" }, { Icon::none, "Playback", "What stopping does" }, { Icon::none, "General", "Motion and recovery" } }),
      devices (std::move (devicePage)),
      permission ("Changes by agents", { { Icon::none, "Apply directly", "Agents change the project themselves" }, { Icon::none, "Ask me first", "You decide about every change" } }),
      afterStop ("The playhead after stopping", { { Icon::none, "Playhead goes back", "To where playback began" }, { Icon::none, "Playhead stays", "Where it stopped" } }),
      samples ("Only the project's own folder"), exports ("Agents can't export")
{
    setTitle ("Settings");
    addAndMakeVisible (pages);
    addChildComponent (*devices);
    addChildComponent (agentForm);
    addChildComponent (playbackForm);
    addChildComponent (generalForm);

    connectRow = agentForm.addRow ("Connections", connect, connect.idealWidth());
    permissionRow = agentForm.addRow ("Changes", permission, permission.idealWidth());
    const int samplesRow = agentForm.addRow ("Load files from", samples, 0, FolderList::height);
    const int exportsRow = agentForm.addRow ("Export files to", exports, 0, FolderList::height);
    agentForm.setNote (samplesRow, "Agents can use files in these folders, and in the folder of the project");
    agentForm.setNote (exportsRow, "Agents can add audio files there, but never replace one");

    const int autosaveRow = generalForm.addRow ("Recovery copy", autosave, 160);
    generalForm.setNote (autosaveRow, "Offered at the next start if the application stops unexpectedly. Your own file isn't touched");

    const int motionRow = generalForm.addRow ("Motion", movement, 160);
    generalForm.setNote (motionRow, "Reduced puts everything in its place at once. Colors still fade");
    movement.setItems ({ { 1 + (int) motion::Setting::system, "Same as the system" }, { 1 + (int) motion::Setting::full, "Full" }, { 1 + (int) motion::Setting::reduced, "Reduced" } });

    playbackForm.addRow ("When stopped", afterStop, afterStop.idealWidth());

    std::vector<Dropdown::Item> intervals { { 15, "Every 15 seconds" }, { 30, "Every 30 seconds" }, { 60, "Every minute" }, { 120, "Every 2 minutes" }, { 300, "Every 5 minutes" }, { 600, "Every 10 minutes" } };
    const int seconds = settings.autosaveSeconds;       // may have been written into the settings file by hand
    if (std::none_of (intervals.begin(), intervals.end(), [=] (auto& i) { return i.id == seconds; })) intervals.push_back ({ seconds, "Every " + juce::String (seconds) + " seconds" });
    autosave.setItems (std::move (intervals));

    connect.setToggleState (settings.agentsMayConnect, juce::dontSendNotification);
    permission.setSelected (settings.agentsMayApply ? 0 : 1);
    samples.setFolders (settings.sampleFolders);
    exports.setFolders (settings.exportFolders);
    autosave.setSelected (settings.autosaveSeconds);
    afterStop.setSelected (settings.staysWhereStopped ? 1 : 0);
    movement.setSelected (1 + (int) settings.motion);

    connect.onClick = [this] { changed(); };
    permission.onChange = [this] (int) { changed(); };
    autosave.onChange = [this] (int) { changed(); };
    afterStop.onChange = [this] (int) { changed(); };
    movement.onChange = [this] (int) { changed(); };
    pages.onChange = [this] (int page) { showPage ((Page) page); };

    for (auto* folders : { &samples, &exports })
    {
        folders->onChange = [this] { changed(); };
        folders->onAdd = [this, folders] { host.chooseFolder ([panel = SafePointer (this), folders] (juce::File f) { if (panel != nullptr) folders->add (f); }); };
    }

    setSize (panelWidth, panelHeight);
    showPage (audio);
    updateNotes();
    startTimerHz (2);
}

void SettingsPanel::showPage (Page page)
{
    pages.setSelected (page);
    devices->setVisible (page == audio);
    agentForm.setVisible (page == agents);
    playbackForm.setVisible (page == playback);
    generalForm.setVisible (page == general);
}

void SettingsPanel::changed()
{
    settings = { autosave.getSelected(), connect.getToggleState(), permission.getSelected() == 0, samples.folders(), exports.folders(), afterStop.getSelected() == 1, (motion::Setting) (movement.getSelected() - 1) };
    host.changed (settings);
    updateNotes();
}

void SettingsPanel::updateNotes()
{
    juce::String text;
    const auto connected = host.agents();

    if (! settings.agentsMayConnect)    text = "No agent can reach the application";
    else if (! connected)               text = "Agents can't connect: " + toJuce (connected.error().message);
    else if (connected->empty())        text = "No agent is connected now";
    else
    {
        juce::StringArray names;
        for (auto& name : *connected) names.addIfNotAlreadyThere (toJuce (name));
        text = "Connected now: " + names.joinIntoString (", ");
    }

    agentForm.setNote (connectRow, text);
    agentForm.setNote (permissionRow, settings.agentsMayApply ? "Every edit is one undo step, listed in the history" : "Their changes wait in the review panel until you accept them");
}

void SettingsPanel::paint (juce::Graphics& g)       { g.fillAll (colour::panel); }

void SettingsPanel::resized()
{
    auto area = getLocalBounds().reduced (margin);
    pages.setBounds (area.removeFromTop (size::controlHeight).withWidth (pages.idealWidth()));
    area.removeFromTop (margin);
    devices->setBounds (area);
    agentForm.setBounds (area);
    playbackForm.setBounds (area);
    generalForm.setBounds (area);
}
}
