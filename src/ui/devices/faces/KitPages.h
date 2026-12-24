#pragma once

#include "dsp/devices/kit/KitParameters.h"
#include "ui/devices/views/DrumView.h"
#include "ui/devices/wavetable/WavetablePages.h"

/** The settings of a kit's drums: one drum at a time, or all of them side by side. */
namespace daw::ui
{
/** One drum: what a full hit looks like, and its settings. */
class PadPage final : public PrefixedPage
{
public:
    PadPage (ShownDevice&, std::size_t pad);
    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    class Hit final : public DrumHit
    {
    public:
        Hit (ShownDevice& d, std::size_t p) : DrumHit (d), pad (p) {}

    private:
        const std::size_t pad;
        void copySettings (dsp::DrumDevice&) const override;
        std::string lengthId() const override       { return std::string (dsp::kit::pads[pad].id) + ".length"; }
    };

    const std::size_t pad;
    Hit hit;

    void placeKnobRow (juce::Rectangle<int> row, Knob::Size, std::initializer_list<const char*> names);
};

/** Every setting of every drum, a row for each drum, so that they can be compared and leveled. */
class DrumTable final : public ControlGroup
{
public:
    explicit DrumTable (ShownDevice&);
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    static constexpr int headerHeight = 18, nameWidth = 78, soundWidth = 86, chokeWidth = 46;
    juce::Rectangle<int> rowOf (int pad) const;
};
}
