#pragma once

#include "Modulation.h"
#include "SoundDisplay.h"
#include "TableDisplay.h"
#include "WavetableDisplays.h"
#include "ui/controls/CurveEditor.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/EnvelopeEditor.h"

/** The settings of the synth, by what they belong to. */
namespace daw::ui
{
/** Controls whose ids share a prefix, such as "osc1.". */
class PrefixedPage : public ControlGroup
{
public:
    PrefixedPage (ShownDevice& d, std::string p) : ControlGroup (d), prefix (std::move (p)) {}

protected:
    const std::string prefix;
    std::string id (const char* name) const             { return prefix + name; }

    void addKnob (const char* name, const char* label)  { addKnobs ({ { id (name), label } }); }
    void placeRow (juce::Rectangle<int> row, std::initializer_list<const char*> names);
};

class OscillatorPage final : public PrefixedPage
{
public:
    OscillatorPage (ShownDevice&, int number);
    void refresh() override;
    void resized() override;

private:
    TableDisplay table;
    Button tableMenu { "Own tables: open, write, save", Icon::folder };
};

/** The sample, or the grains. */
class SoundPage final : public PrefixedPage
{
public:
    SoundPage (ShownDevice&, SoundDisplay::Kind);
    void refresh() override;
    void resized() override;

private:
    const SoundDisplay::Kind kind;
    SoundDisplay sound;
    Button soundMenu { "Own sounds: open", Icon::folder };
};

class SubAndNoisePage final : public ControlGroup
{
public:
    explicit SubAndNoisePage (ShownDevice&);
    void resized() override;
};

class SynthFilterPage final : public PrefixedPage
{
public:
    SynthFilterPage (ShownDevice&, int number);
    void refresh() override;
    void resized() override;

private:
    SynthFilterCurve curve;
};

/** How notes are played. The level is in the frame. */
class VoicePage final : public ControlGroup
{
public:
    explicit VoicePage (ShownDevice&);
    void refresh() override;
    void resized() override;
};

class SynthEnvelopePage final : public PrefixedPage
{
public:
    SynthEnvelopePage (ShownDevice&, int number);
    void refresh() override;
    void resized() override;

private:
    EnvelopeEditor editor;
};

class SynthLfoPage final : public PrefixedPage
{
public:
    SynthLfoPage (ShownDevice&, int number);
    void refresh() override;
    void resized() override;

private:
    LfoDisplay display;
    CurveEditor curve;                      // in its place for the shape that is drawn
    std::string curveText;

    void showCurve();
};

class MacroPage final : public ControlGroup
{
public:
    explicit MacroPage (ShownDevice&);
    void refresh() override;
    void resized() override;
};

/** What modulates what in the synth: a row for each connection, and the amount of each by its number, for automation. */
class ConnectionsPage final : public ControlGroup
{
public:
    ConnectionsPage (ShownDevice&, ModulationMap&);
    void refresh() override;
    void resized() override;

private:
    ModulationMap& map;
    ModulationList list;
};
}
