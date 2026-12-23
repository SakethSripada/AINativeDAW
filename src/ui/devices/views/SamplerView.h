#pragma once

#include "ui/controls/Choice.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/EnvelopeEditor.h"
#include "ui/devices/displays/SampleView.h"

namespace daw::ui
{
/** The part of the sample that plays, and the loop in it. */
class SamplerWave final : public SampleView
{
public:
    using SampleView::SampleView;

private:
    std::vector<Handle> handles() const override;
    void drawSample (juce::Graphics&, const SampleOutline&) override;
};

class SamplerView final : public DeviceView
{
public:
    explicit SamplerView (std::unique_ptr<ShownDevice>);
    ~SamplerView() override;

    int idealWidth() const override                     { return 900; }
    void refresh() override;
    void resized() override;

    SamplerWave& wave()                                 { return waveform; }
    void showPage (int);

private:
    /** Settings that aren't needed all at once share a place, one page at a time. */
    class Page;
    class LevelPage;
    class FilterPage;
    class PitchPage;
    class LfoPage;
    class NotesPage;

    SamplerWave waveform { device };
    SampleBar bar { device, waveform };
    Segmented tabs;
    std::vector<std::unique_ptr<Page>> pages;
};
}
