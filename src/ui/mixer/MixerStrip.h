#pragma once

#include "ui/library/LibraryItem.h"
#include "ui/controls/Fader.h"
#include "ui/controls/Knob.h"
#include "ui/mixer/StripGroup.h"
#include "ui/support/CanvasDrag.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** One channel of the mixer: a track, a group or the master. */
class MixerStrip final : public juce::Component, public HintSource, public DropReceiver
{
public:
    MixerStrip (Workspace&, StripGroup&, int channel);

    const int channel;                      // a track number, or masterChannel

    void update();                          // after the project changed
    void showValues();                      // of level and pan, which automation may move
    void arrange()                          { resized(); }      // after the rows or what is shown changed
    void showLevels();                      // once per frame
    void rename();

    /** The place among the strip's devices for one that is dropped here. */
    int insertionAt (juce::Point<int> position) const;
    void showInsertion (int index);         // -1 for none

    StripLayout layout() const              { return { getLocalBounds(), widthMode(), group.rows() }; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;
    std::optional<Drop> dropAt (juce::Point<int>, const LibraryItems&) override;

    std::function<void (int track)> onRename;

    /** A track with this effect alone, or with none, and a send to it from each of these tracks. */
    static juce::String returnScript (const std::vector<int>& from, const juce::String& name, const juce::String& device);

private:
    enum class Part { none, name, fold, slot, power, source, add, send, addSend, arm, mute, solo, level, peak, output };
    struct Place { Part part = Part::none; int slot = 0; bool operator== (const Place&) const = default; };

    Workspace& workspace;
    StripGroup& group;
    Fader fader;
    Knob pan { ValueSpec::pan ("Pan"), Knob::Size::strip, true };
    Knob stereoWidth;
    Place hovered, pressed;
    int firstSlot = 0, insertion = -1;
    FineDrag sendDrag;
    bool isDraggingSend = false;
    bool isDraggingSlot = false;

    struct Drawn { int left = 0, leftPeak = 0, right = 0, rightPeak = 0; juce::String highest; bool hasClipped = false; bool operator== (const Drawn&) const = default; } drawn;

    /** By how much a device in a slot turns down now. */
    struct SlotMeter
    {
        int device = 0;
        te::SafeSelectable<te::Plugin> plugin;
        int pixels = 0;
    };
    std::vector<SlotMeter> slotMeters;

    bool isMaster() const                   { return channel == masterChannel; }
    StripWidth widthMode() const            { return isMaster() ? StripWidth::wide : group.choices().width; }
    bool isNarrow() const                   { return widthMode() == StripWidth::narrow; }
    bool isGroupFolded() const;
    bool showsSendLevel() const             { return ! isMaster() && group.sendOnFaders() != 0; }
    double shownLevel() const;              // of the fader, or of the send that it stands for
    const std::vector<DeviceItem>& devices() const      { return workspace.scene.devicesOn (channel); }
    juce::String channelName() const;
    Place find (juce::Point<int>) const;
    void setHovered (Place);
    juce::Rectangle<int> meterArea() const;
    juce::Rectangle<int> toggleArea (Part) const;
    juce::Rectangle<int> foldArea() const;
    juce::Rectangle<int> sourceArea (int row) const;            // the mark of a slot whose device listens to another track
    void scrollSlots (int by);
    void showReductions();
    void addDeviceHere();
    const SendItem* sendTo (int receiver) const;
    int receiverAt (int row) const;         // 0 below the last one
    int sendsIn() const;                    // how many send to this track
    void dragSend (const juce::MouseEvent&);
    void showSendMenu (int receiver);
    void showNewSendMenu();
    void showOutputMenu();
    void paintSends (juce::Graphics&, const StripLayout&);
    void selectUpTo();
    void paintName (juce::Graphics&, const StripLayout&);
    void paintSlots (juce::Graphics&, const StripLayout&);
    void paintSlot (juce::Graphics&, juce::Rectangle<int> box, const DeviceItem&, bool isOver);
    void paintScrollMarks (juce::Graphics&, juce::Rectangle<int> rows, bool hasMoreAbove, bool hasMoreBelow);
    void paintScale (juce::Graphics&, const StripLayout&);
    void paintEmpty (juce::Graphics&, juce::Rectangle<int>, bool isOver);
    void paintFaderArea (juce::Graphics&, const StripLayout&);
    void paintText (juce::Graphics&, const StripLayout&);
};
}
