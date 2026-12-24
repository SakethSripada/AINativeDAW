#pragma once

#include "ui/library/LibraryItem.h"
#include "ui/controls/Fader.h"
#include "ui/controls/Knob.h"
#include "ui/mixer/StripLayout.h"
#include "ui/support/CanvasDrag.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
class MixerStrip;

/** What strips do together: moving the faders of a selection, swiping over buttons, and
    dragging devices from one to another. */
class StripGroup
{
public:
    virtual ~StripGroup() = default;

    virtual void beginChange (const juce::String& label) = 0;
    virtual void setLevel (int channel, double db) = 0;         // the other selected strips move as far
    virtual void setPan (int channel, double) = 0;
    virtual void setSend (int from, int to, double db) = 0;     // makes one if there is none
    virtual void endChange (bool shouldKeep) = 0;
    virtual void toggle (MixerStrip&, bool isSolo) = 0;         // every strip that a swipe passes
    virtual void dragSlot (int device, juce::Point<int> screenPosition) = 0;
    virtual void dropSlot (juce::ModifierKeys) = 0;
    virtual MixerStrip* stripAt (juce::Point<int> screenPosition) = 0;
};

/** One channel of the mixer: a track, a group or the master. */
class MixerStrip final : public juce::Component, public HintSource, public DropReceiver
{
public:
    MixerStrip (Workspace&, StripGroup&, int channel);

    const int channel;                      // a track number, or masterChannel

    void setWidthMode (StripWidth);
    void update();                          // after the project or selection changed
    void showValues();                      // of level and pan, which automation may move
    void showLevels();                      // once per frame
    void rename();

    /** The place among the strip's devices for one that is dropped here. */
    int insertionAt (juce::Point<int> position) const;
    void showInsertion (int index);         // -1 for none

    StripLayout layout() const              { return { getLocalBounds(), widthMode }; }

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

private:
    enum class Part { none, name, slot, power, add, send, addSend, arm, mute, solo, level, peak, output };
    struct Place { Part part = Part::none; int slot = 0; bool operator== (const Place&) const = default; };

    Workspace& workspace;
    StripGroup& group;
    StripWidth widthMode = StripWidth::normal;
    Fader fader;
    Knob pan { ValueSpec::pan ("Pan"), Knob::Size::strip, true };
    Place hovered, pressed;
    int firstSlot = 0, firstSend = 0, insertion = -1;
    FineDrag sendDrag;
    bool isDraggingSend = false;
    bool isDraggingSlot = false;

    struct Drawn { int left = 0, leftPeak = 0, right = 0, rightPeak = 0; juce::String highest; bool hasClipped = false; bool operator== (const Drawn&) const = default; } drawn;

    bool isMaster() const                   { return channel == masterChannel; }
    const std::vector<DeviceItem>& devices() const      { return workspace.scene.devicesOn (channel); }
    juce::String channelName() const;
    Place find (juce::Point<int>) const;
    void setHovered (Place);
    juce::Rectangle<int> meterArea() const;
    juce::Rectangle<int> toggleArea (Part) const;
    int slotRows() const                    { return (int) devices().size() + 1; }
    void scrollSlots (int by);
    void scrollSends (int by);
    const SendItem* sendTo (int receiver) const;
    int receiverAt (int row) const;         // 0 below the last one
    double sendLevelAt (int row) const;
    void dragSend (const juce::MouseEvent&);
    void showSendMenu (int receiver);
    void showNewSendMenu();
    void showOutputMenu();
    void paintSends (juce::Graphics&, const StripLayout&);
    void selectUpTo();
    void paintName (juce::Graphics&, const StripLayout&);
    void paintSlots (juce::Graphics&, const StripLayout&);
    void paintEmpty (juce::Graphics&, juce::Rectangle<int>, bool isOver);
    void paintFaderArea (juce::Graphics&, const StripLayout&);
    void paintText (juce::Graphics&, const StripLayout&);
};
}
