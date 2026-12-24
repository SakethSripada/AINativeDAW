#pragma once

#include "dsp/devices/wavetable/Parameters.h"
#include "dsp/synth/Connections.h"
#include "ui/devices/DeviceView.h"

namespace daw::ui
{
/** The connections of a synth: what moves what, how far. They are one text of the device, which this
    reads and writes. */
class ModulationMap
{
public:
    explicit ModulationMap (ShownDevice& d) : device (d) {}

    using Connection = dsp::polysynth::Connection;
    struct Used { int slot = 0; Connection connection; float scale = 1.0f; };      // the scale is a parameter of its own, for automation

    /** Reads the connections again. True if any has changed. */
    bool update();
    const std::vector<Used>& list() const                   { return used; }

    /** What moves this parameter, or 0 if nothing can. */
    static int targetFor (std::string_view parameterId);
    static juce::Colour colourOf (int source);
    static juce::String nameOfSource (int source);
    static juce::String nameOfTarget (int target);
    static juce::String amountText (const Connection&);

    /** One undo step. Nothing happens if there is already such a connection. */
    void connect (int source, int target);
    void remove (int slot);
    void set (int slot, const Connection&, const juce::String& label);

    /** The same as part of a drag. */
    void change (int slot, const Connection&);

    /** The parameter that scales a connection. */
    static std::string scaleId (int slot)                   { return "mod" + std::to_string (slot + 1) + ".amount"; }

    /** Shows the connections of a knob as a ring, and adds them to its menu. */
    void attach (ParameterKnob&);
    void show (ParameterKnob&) const;

private:
    ShownDevice& device;
    std::string text;
    dsp::polysynth::ConnectionList connections;
    std::vector<Used> used;
};

/** A source of modulation that can be dragged onto any knob it can move. */
class SourceChip final : public juce::Component, public HintSource
{
public:
    SourceChip (int modulationSource, juce::String shortName);

    const int source;
    std::function<void()> onChoose;
    std::function<void (juce::Point<int> screenPosition)> onDrag;
    std::function<void()> onDrop;

    void setChosen (bool isNow)             { if (std::exchange (isChosen, isNow) != isNow) repaint(); }
    void setCount (int n)                   { if (std::exchange (count, n) != n) repaint(); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override       { if (onChoose) onChoose(); }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
    void mouseExit (const juce::MouseEvent&) override       { repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    const juce::String name;
    bool isChosen = false, isDragging = false;
    int count = 0;                          // of things it moves
};

/** Every connection as a row: source, target, amount in the unit of the target, and what scales it. */
class ModulationList final : public juce::Component
{
public:
    ModulationList (ShownDevice&, ModulationMap&);
    ~ModulationList() override;

    void refresh();
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    class Row;

    ShownDevice& device;
    ModulationMap& map;
    juce::Component content;
    juce::Viewport viewport;
    std::vector<std::unique_ptr<Row>> rows;
};
}
