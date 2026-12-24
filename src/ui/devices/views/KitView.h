#pragma once

#include "dsp/devices/kit/KitParameters.h"
#include "ui/devices/views/DrumView.h"
#include "ui/devices/wavetable/WavetablePages.h"

namespace daw::ui
{
/** The drums of a kit. A click plays one, louder near the top, and shows its settings. */
class KitPads final : public juce::Component, public HintSource
{
public:
    explicit KitPads (ShownDevice&);
    ~KitPads() override                         { release(); }

    std::function<void (int pad)> onChoose;
    int chosen() const                          { return shown; }
    juce::Rectangle<int> areaOf (int pad) const;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override             { release(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    static constexpr int columns = 5, rows = 4, gap = 3;
    ShownDevice& device;
    int shown = 0;
    bool isPlaying = false;

    int padAt (juce::Point<int>) const;
    void release();
};

/** One drum: what a full hit looks like, and its settings. */
class PadPage final : public PrefixedPage
{
public:
    PadPage (ShownDevice&, std::size_t pad);
    void refresh() override;
    void resized() override;

private:
    class Hit final : public DrumHit
    {
    public:
        Hit (ShownDevice& d, std::size_t p) : DrumHit (d), pad (p) {}

    private:
        const std::size_t pad;
        void copySettings (dsp::DrumDevice&) const override;
        std::string lengthId() const override   { return std::string (dsp::kit::pads[pad].id) + ".length"; }
    };

    Hit hit;
};

class KitView final : public DeviceView
{
public:
    explicit KitView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override             { return 790; }
    KitPads& pads()                             { return keys; }
    void refresh() override;
    void resized() override;

private:
    KitPads keys { device };
    std::vector<std::unique_ptr<PadPage>> pages;
};
}
