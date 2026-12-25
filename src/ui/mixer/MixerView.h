#pragma once

#include "ui/controls/Choice.h"
#include "ui/controls/EmptyState.h"
#include "ui/mixer/MasterPanel.h"
#include "ui/mixer/MixerLabels.h"
#include "ui/mixer/MixerStrip.h"
#include "ui/support/Pane.h"
#include <set>

namespace daw::ui
{
/** A strip for every track and group in the order of the arrangement, with the master fixed
    at the right. The tracks of a folded group show as its one strip. */
class MixerView final : public Pane, private Workspace::Listener, private Selection::Listener, public StripGroup, private FrameClock::Client
{
public:
    explicit MixerView (Workspace&);
    ~MixerView() override;

    MixerStrip* strip (int channel) const;          // null for a track in a folded group

    const MixerChoices& choices() const override    { return chosen; }
    void setChoices (const MixerChoices&);          // reports nothing
    std::function<void (const MixerChoices&)> onChoices;

    bool isFolded (int group) const override        { return folded.contains (group); }
    void setFolded (int group, bool) override;
    void setSendOnFaders (int receiver) override;
    int sendOnFaders() const override               { return receiverOnFaders; }
    MixerStrip* stripAt (juce::Point<int> screenPosition) override;

    bool canPerform (Action) const override;
    void performAction (Action) override;
    void reveal (const Destination&) override;
    bool stepBack() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

private:
    Workspace& workspace;
    MixerChoices chosen;
    StripRows shownRows;
    std::set<int> folded;                                   // groups
    std::set<int> knownTracks;                              // whose groups the user has seen
    bool isPressCanceled = false;
    int receiverOnFaders = 0, topSend = 0;
    Segmented widths { "Strip width", { { Icon::none, "Narrow", "Narrow strips" }, { Icon::none, "Normal", "Normal strips" }, { Icon::none, "Wide", "Wide strips" } } };
    Button inserts { "Show inserts", Icon::none, "Inserts" }, sends { "Show sends", Icon::none, "Sends" }, routing { "Show outputs", Icon::none, "Outputs" };
    Button addGroup { "New group", Icon::plus, "Group", Button::Face::solid };
    Button sendLevels { "Show levels on the faders", Icon::cross, {}, Button::Face::solid };
    juce::String sendLevelsText;
    MixerLabels labels;
    juce::Component content;
    juce::Viewport viewport;
    std::vector<std::unique_ptr<MixerStrip>> strips;
    MixerStrip master;
    MasterPanel masterPanel;

    std::optional<ProjectDrag> change;
    std::vector<commands::Session::PropertyValue> values;
    std::vector<std::pair<int, double>> levelsBefore;       // of the selected strips
    std::vector<int> toggled;
    struct SendBefore { int from = 0, send = 0; double level = -100.0; };          // send 0 for a new one
    std::optional<std::vector<SendBefore>> sendsBefore;     // to the track that a drag is about
    juce::String toggleTo;

    struct SlotDrag { int device = 0; MixerStrip* over = nullptr; int index = 0; } slotDrag;

    static constexpr int masterWidth = 210;

    void sceneChanged (int parts) override;
    void recordingChanged() override        { for (auto& s : strips) s->repaint (s->layout().toggles); }
    void selectionChanged() override;
    void frame (double seconds) override;
    void rebuild();
    void foldNewDrums();
    void selectShown();
    bool feeds (int from, int to) const;
    void updateStrips();
    void placeMasterPanel();
    StripRows rowsNow() const;
    bool isHidden (const TrackItem&) const;
    void choose (const std::function<void (MixerChoices&)>& change);
    void showChoices();
    juce::Rectangle<int> stripArea() const;
    void showCurrent();

    const StripRows& rows() const override                  { return shownRows; }
    int firstSend() const override                          { return topSend; }
    void scrollSends (int by) override;
    std::vector<int> tracksWith (int channel) const override;
    std::vector<int> shownTracks() const override;
    void beginPress() override                              { isPressCanceled = false; }
    void beginChange (const juce::String& label) override;
    void setLevel (int channel, double db) override;
    void setPan (int channel, double) override;
    void setStereoWidth (int channel, double) override;
    void setSend (int from, int to, double db) override;
    void endChange (bool shouldKeep) override;
    void toggle (MixerStrip&, bool isSolo) override;
    void dragSlot (int device, juce::Point<int>) override;
    void dropSlot (juce::ModifierKeys) override;
    bool cancelSlotDrag();
    int neighbor (int by) const;
};
}
