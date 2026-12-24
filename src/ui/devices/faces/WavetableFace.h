#pragma once

#include "ui/devices/displays/KeysDisplay.h"
#include "ui/devices/faces/SynthFace.h"

namespace daw::ui
{
/** The synth: its wave as a landscape, beside it the filter and the shape of a note, and below them the knobs that the
    sound's maker gave names to. A sound without such knobs shows those that matter in every sound. */
class WavetableFace final : public SynthFace
{
public:
    explicit WavetableFace (std::unique_ptr<ShownDevice>);

    int dockedWidth() const override                    { return 520; }
    void refresh() override;

    /** What makes the sound: three oscillators, the sample, the grains. The first that is on is in the picture. */
    static constexpr int numSources = 5;
    int shownSource() const                             { return source; }
    bool hasMacros() const                              { return isWithMacros; }

private:
    enum class Own { oscillators, sounds };

    ModulatedValue motion { device, modulation };
    std::array<std::unique_ptr<DeviceDisplay>, (std::size_t) numSources> waves;
    std::array<std::unique_ptr<SynthFilterCurve>, (std::size_t) dsp::polysynth::numFilters> filters;
    EnvelopeEditor shape;
    KeysDisplay keys { device, 36, 96 };
    int source = 0, filter = 0;
    bool isWithMacros = false;

    void showNames();
    Pages makePart (int) override;
    void layOutPart (int, Pages&) override;
    void layOut (Page, juce::Point<int>) override;
};
}
