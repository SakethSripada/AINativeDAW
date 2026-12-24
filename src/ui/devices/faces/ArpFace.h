#pragma once

#include "ui/devices/displays/ArpNotes.h"
#include "ui/devices/faces/DeviceFace.h"
#include "ui/devices/faces/TimeBox.h"

namespace daw::ui
{
/** What the chosen step of an arpeggiator plays. These are parts of its pattern and not parameters. */
class ArpStepRow final : public juce::Component
{
public:
    ArpStepRow (ShownDevice&, ArpSteps&);

    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    ShownDevice& device;
    ArpSteps& steps;
    Segmented kinds;
    std::vector<std::unique_ptr<SliderBar>> bars;           // key, octave, velocity, strikes and chance
    int shown = -1;

    void add (ValueSpec, void (*write) (dsp::arp::Step&, double));
};

/** The notes that it will play, and in what order, how fast and how long. */
class ArpFace final : public DeviceFace
{
public:
    explicit ArpFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 880, 480 }; }
    int dockedWidth() const override                    { return 500; }
    void refresh() override;

private:
    ArpNotes notes { device };
    ArpStepRow stepRow { device, notes.pattern() };
    TimeBox note { device, "rate", "Speed" }, freely { device, "speed", "Speed" };
    Segmented feel;                                     // even, dotted or triplet
    ParameterChoice orderMenu { device, "order", "Order" };
    bool wasFree = false;

    void layOut (Page, juce::Point<int> size) override;
};
}
