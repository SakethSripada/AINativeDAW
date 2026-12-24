#pragma once

#include "dsp/devices/fm/FmParameters.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/SoundingNotes.h"

/** Drawings of one operator of the FM synth. */
namespace daw::ui
{
/** The envelope of an operator, with a point for the end of every stage. Those between attack and
    release move freely, so the way down can have a bend or a second rise. */
class OperatorEnvelope final : public DeviceDisplay
{
public:
    OperatorEnvelope (ShownDevice& d, std::string p, juce::Colour c) : DeviceDisplay (d), prefix (std::move (p)), tint (c) {}

    /** The line as it is drawn, in the display's coordinates. */
    juce::Path line() const;

private:
    const std::string prefix;
    const juce::Colour tint;

    struct Shape { float start, attack, hold, decay, slope, held, release, startY, breakY, sustainY; };
    Shape shape() const;
    bool isNarrow() const                   { return getWidth() < 160; }
    float top() const                       { return 10.0f; }
    float bottom() const                    { return (float) getHeight() - 7.0f; }
    float stageWidth() const                { return ((float) getWidth() - 34.0f) / 6.0f; }
    float widthOf (const char* name) const  { return ParameterAxis (device, prefix + name).fractionOf (value (prefix + name)) * stageWidth(); }
    float heightOf (const char* name) const { return bottom() - ParameterAxis (device, prefix + name).fractionOf (value (prefix + name)) * (bottom() - top()); }
    Axis timeAxis (const char* name, float from) const;
    Axis levelAxis (const char* name) const;

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

/** How the level of an operator follows the keys: a corner with a slope to each side. */
class KeyScaling final : public DeviceDisplay
{
public:
    KeyScaling (ShownDevice& d, std::string p, juce::Colour c) : DeviceDisplay (d), prefix (std::move (p)), tint (c) {}

private:
    const std::string prefix;
    const juce::Colour tint;

    float xOf (float key) const             { return (float) getWidth() * key / 127.0f; }
    float yOf (float db) const              { return (float) getHeight() * (0.5f - juce::jlimit (-48.0f, 24.0f, db) / 110.0f); }
    float levelAt (float key) const;

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

/** One cycle of an operator's waveform, turned by what modulates it as at the start of a note. */
class OperatorWave final : public DeviceDisplay
{
public:
    OperatorWave (ShownDevice& d, int operatorIndex, juce::Colour c) : DeviceDisplay (d), index (operatorIndex), tint (c) {}

private:
    static constexpr int points = 160;
    const int index;
    const juce::Colour tint;
    std::array<float, points> wave {};

    void valuesChanged() override;
    void draw (juce::Graphics&) override;
};

/** How far open the envelope of an operator is for a note: 1 at its full level and 0 when it is silent, in decibels. */
float operatorLevel (const ShownDevice&, int index, const SoundingNotes::Note&);

/** The envelope of an operator in a small area, without anything to take hold of. */
juce::Path smallEnvelope (const ShownDevice&, int index, juce::Rectangle<float> area);
}
