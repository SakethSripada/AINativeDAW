#pragma once

#include "ui/controls/Choice.h"
#include "ui/devices/displays/EnvelopeEditor.h"
#include "ui/devices/displays/KeysDisplay.h"
#include "ui/devices/displays/SamplerWave.h"
#include "ui/devices/faces/DeviceFace.h"
#include "ui/devices/faces/PlayTiles.h"

namespace daw::ui
{
/** The sampler: the sample over the whole width, with everything that shapes it below. The full page has three parts. */
class SamplerFace final : public DeviceFace
{
public:
    explicit SamplerFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 880, 570 }; }
    int dockedWidth() const override                    { return 520; }
    int numParts() const override                       { return numPages; }
    void showPart (int) override;
    void refresh() override;

    SamplerWave& wave()                                 { return waveform; }
    Button& findRootButton()                            { return findRoot; }

private:
    enum Part { sound, filterAndPitch, movement, numPages };

    SamplerWave waveform { device };
    SampleBar bar { device, waveform };
    PlayTiles ways { device };
    KeysDisplay keys { device, 36, 96 };
    EnvelopeEditor level { device, { {}, "attack", "hold", "decay", "sustain", "release", {}, {} } };
    EnvelopeEditor filter { device, { {}, "filterAttack", {}, "filterDecay", "filterSustain", "filterRelease", {}, {} } };
    EnvelopeEditor pitch { device, { {}, "pitchAttack", {}, "pitchDecay", {}, {}, {}, {} } };
    Segmented tabs;
    Button findRoot { "Find the root note", Icon::none, "Find root", Button::Face::solid };

    void layOut (Page, juce::Point<int>) override;
    void layOutSound();
    void layOutFilterAndPitch();
    void layOutMovement();
};
}
