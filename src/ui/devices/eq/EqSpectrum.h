#pragma once

#include "dsp/devices/eq/EqDevice.h"
#include "dsp/spectral/SpectrumAnalyzer.h"
#include "ui/devices/ShownDevice.h"
#include "ui/devices/displays/SpectrumPath.h"
#include "ui/devices/displays/TapReader.h"
#include <array>
#include <memory>

namespace daw::ui
{
/** The sound before and after an equalizer, and that of another track to compare with. The
    device sends its audio here from the first update until this is stopped. */
class EqSpectrum
{
public:
    explicit EqSpectrum (ShownDevice&);

    /** Takes what has arrived. True if a line has moved enough to see. */
    bool update();
    /** For a graph that can't be seen. The next update listens again. */
    void stop();

    /** Another track that has an equalizer, by the number of that device, 0 for none, and the color of the track. */
    void compareWith (int otherDevice, juce::Colour trackColor = {});
    int comparedDevice() const                          { return other != nullptr ? other->number : 0; }
    juce::Colour comparedColor() const                  { return otherColor; }

    static constexpr float floor = -90.0f;

    const SpectrumLevels& before() const                { return lines[0].levels; }
    const SpectrumLevels& after() const                 { return lines[1].levels; }
    const SpectrumLevels& compared() const              { return lines[2].levels; }

private:
    struct Line
    {
        std::unique_ptr<TapReader> tap {};              // only while it listens
        dsp::SpectrumAnalyzer analyzer {};
        double sampleRate = 0.0;
        SpectrumLevels levels = quiet();
    };

    ShownDevice& device;
    std::unique_ptr<ShownDevice> other;                 // outlives the reader of its tap
    juce::Colour otherColor;
    std::array<Line, 3> lines;

    static SpectrumLevels quiet()                       { SpectrumLevels l; l.fill (floor); return l; }
    static void listen (Line&, const ShownDevice&, bool toInput);
    bool read (Line&);
};
}
