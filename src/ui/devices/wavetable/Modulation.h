#pragma once

#include "dsp/synth/Connections.h"
#include "ui/devices/DeviceView.h"
#include "ui/modulation/SourceChip.h"

namespace daw::ui
{
/** The connections of a synth: what moves what, how far. They are one text of the device, which this
    reads and writes. */
class ModulationMap
{
public:
    ModulationMap (ShownDevice& d, const dsp::polysynth::ParameterTable& t) : device (d), table (t) {}

    using Connection = dsp::polysynth::Connection;
    struct Used { int slot = 0; Connection connection; float scale = 1.0f; };      // the scale is a parameter of its own, for automation

    /** Reads the connections again. True if any has changed. */
    bool update();
    const std::vector<Used>& list() const                   { return used; }

    /** What moves this parameter, or 0 if nothing can. */
    int targetFor (std::string_view parameterId) const;
    static juce::Colour colorOf (int source);
    juce::String nameOfSource (int source) const;
    juce::String nameOfTarget (int target) const;
    juce::String amountText (const Connection&) const;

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

    const dsp::polysynth::ParameterTable& parameters() const    { return table; }

private:
    ShownDevice& device;
    const dsp::polysynth::ParameterTable& table;
    std::string text;
    dsp::polysynth::ConnectionList connections;
    std::vector<Used> used;
};

/** Every connection as a row: source, target, amount in the unit of the target, and what scales it. */
class ModulationList final : public juce::Component
{
public:
    ModulationList (ShownDevice&, ModulationMap&);
    ~ModulationList() override;

    /** What to do for the first one, where that isn't dragging a source. */
    void setTextWhenEmpty (juce::String t)                  { textWhenEmpty = std::move (t); repaint(); }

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
    juce::String textWhenEmpty { "Drag a source onto a knob to move it" };
};
}
