#pragma once

#include "ui/controls/Choice.h"
#include "ui/controls/ToolRow.h"
#include "ui/controls/EmptyState.h"
#include "ui/mixer/LoudnessReadout.h"
#include "ui/mixer/MixerStrip.h"
#include "ui/support/Pane.h"

namespace daw::ui
{
/** A strip for every track and group in the order of the arrangement, with the master fixed
    at the right. */
class MixerView final : public Pane, private Workspace::Listener, private Selection::Listener, public StripGroup, private FrameClock::Client
{
public:
    explicit MixerView (Workspace&);
    ~MixerView() override;

    std::function<void (int track)> onRenameTrack;

    MixerStrip* strip (int channel) const;
    MixerStrip* stripAt (juce::Point<int> screenPosition) override;

    bool canPerform (Action) const override;
    void performAction (Action) override;
    void reveal (const Destination&) override       { showCurrent(); }
    bool stepBack() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

private:
    Workspace& workspace;
    StripWidth widthMode = StripWidth::normal;
    Segmented widths { "Strip width", { { Icon::none, "Narrow", "Narrow strips" }, { Icon::none, "Normal", "Normal strips" }, { Icon::none, "Wide", "Wide strips" } } };
    Button addGroup { "New group", Icon::plus, "Group", Button::Face::solid };
    ToolRow toolRow;
    juce::Component content;
    juce::Viewport viewport;
    std::vector<std::unique_ptr<MixerStrip>> strips;
    MixerStrip master;
    LoudnessReadout loudness;

    std::optional<ProjectDrag> change;
    std::vector<commands::Session::PropertyValue> values;
    std::vector<std::pair<int, double>> levelsBefore;       // of the selected strips
    std::vector<int> toggled;
    std::optional<int> sendBefore;                          // the send that is dragged, 0 for a new one
    juce::String toggleTo;

    struct SlotDrag { int device = 0; MixerStrip* over = nullptr; int index = 0; } slotDrag;

    static constexpr int labelWidth = 52, masterWidth = 150;

    void sceneChanged (int parts) override;
    void recordingChanged() override        { for (auto& s : strips) s->repaint (s->layout().toggles); }
    void selectionChanged() override;
    void frame (double seconds) override;
    void rebuild();
    juce::Rectangle<int> stripArea() const;
    void showCurrent();

    void beginChange (const juce::String& label) override;
    void setLevel (int channel, double db) override;
    void setPan (int channel, double) override;
    void setSend (int from, int to, double db) override;
    void endChange (bool shouldKeep) override;
    void toggle (MixerStrip&, bool isSolo) override;
    void dragSlot (int device, juce::Point<int>) override;
    void dropSlot (juce::ModifierKeys) override;
    bool cancelSlotDrag();
    int neighbor (int by) const;
};
}
