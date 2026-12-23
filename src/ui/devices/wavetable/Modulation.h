#pragma once

#include "dsp/devices/wavetable/Parameters.h"
#include "ui/devices/DeviceView.h"

namespace daw::ui
{
/** The modulation slots of a wavetable synth as connections: which source moves what, how far. */
class ModulationMap
{
public:
    explicit ModulationMap (ShownDevice& d) : device (d) {}

    struct Connection { int slot = 0, source = 0, target = 0; float amount = 0.0f; };

    /** Reads the slots again. True if any connection has changed. */
    bool update();
    const std::vector<Connection>& list() const             { return connections; }

    /** The modulation target that is this parameter, or 0 if it can't be modulated. */
    static int targetFor (std::string_view parameterId);
    static juce::Colour colourOf (int source);
    juce::String nameOfSource (int source) const;

    /** One undo step. Nothing happens if there is already such a connection. */
    void connect (int source, int target);
    void remove (int slot);

    static std::string idOf (int slot, const char* parameter)   { return "mod" + std::to_string (slot + 1) + "." + parameter; }

    /** Shows the connections of a knob as a ring, and adds them to its menu. */
    void attach (ParameterKnob&);
    void show (ParameterKnob&) const;

private:
    ShownDevice& device;
    std::vector<Connection> connections;
    std::vector<float> values;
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

/** Every connection as a row: source, target, amount, and what scales it. */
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
