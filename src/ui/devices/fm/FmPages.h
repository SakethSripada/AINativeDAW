#pragma once

#include "ui/devices/wavetable/WavetablePages.h"

/** What the FM synth's view shows of one operator, one page at a time, and of all together. */
namespace daw::ui
{
/** The envelope of an operator, with a point for the end of every stage. Those between attack and
    release move freely, so the way down can have a bend or a second rise. */
class OperatorEnvelope final : public DeviceDisplay
{
public:
    OperatorEnvelope (ShownDevice& d, std::string p, juce::Colour c) : DeviceDisplay (d), prefix (std::move (p)), tint (c) {}

private:
    const std::string prefix;
    const juce::Colour tint;

    struct Shape { float start, attack, hold, decay, slope, held, release, startY, breakY, sustainY; };
    Shape shape() const;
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

/** One operator: its name and switches above, and below a page of settings. */
class OperatorPages final : public PrefixedPage
{
public:
    OperatorPages (ShownDevice&, int index);

    enum Page { tone, envelope, keys, inputs, numPages };
    void show (Page);

    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    const int index;
    const juce::Colour tint;
    Page page = tone;
    OperatorWave wave;
    OperatorEnvelope shape;
    KeyScaling scaling;

    std::vector<std::pair<Page, std::string>> placed;       // which controls belong to a page
    juce::Colour knobColor() const override     { return tint; }
    void own (Page, std::initializer_list<const char*> names);
};

/** What all operators have in common. */
class CommonPage final : public ControlGroup
{
public:
    explicit CommonPage (ShownDevice&);
    void refresh() override;
    void resized() override;
};
}
