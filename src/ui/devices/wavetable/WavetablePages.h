#pragma once

#include "SoundDisplay.h"
#include "WavetableDisplays.h"
#include "ui/controls/CurveEditor.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/EnvelopeEditor.h"

/** The parts of the wavetable synth's view that take turns in one place. */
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

class VoicePage final : public ControlGroup
{
public:
    /** Without the level for a page whose frame has it. */
    explicit VoicePage (ShownDevice&, bool withLevel = true);
    void refresh() override;
    void resized() override;

private:
    const bool hasLevel;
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
}
