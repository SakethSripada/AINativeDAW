#pragma once

#include "dsp/devices/eq/EqDevice.h"
#include "dsp/spectral/SpectrumAnalyser.h"
#include "ui/devices/ShownDevice.h"

namespace daw::ui
{
/** The sound before and after an equaliser, and that of another track to compare with. The
    device only sends its audio here while this is active. */
class EqSpectrum
{
public:
    explicit EqSpectrum (ShownDevice& d) : device (d) {}
    ~EqSpectrum()                                       { setActive (false); }

    void setActive (bool);

    /** Takes what has arrived. True if a line has moved enough to see. */
    bool update();

    /** Another track that has an equaliser, by the number of that device; 0 for none. */
    void compareWith (int otherDevice);
    int comparedDevice() const                          { return other != nullptr ? other->number : 0; }
    juce::Colour comparedColour() const                 { return other != nullptr ? other->colour() : juce::Colour(); }

    using Levels = std::array<float, dsp::SpectrumAnalyser::numBins>;
    static constexpr float floor = -90.0f;

    const Levels& before() const                        { return lines[0].levels; }
    const Levels& after() const                         { return lines[1].levels; }
    const Levels& compared() const                      { return lines[2].levels; }

private:
    struct Line
    {
        dsp::AudioTap* tap = nullptr;
        dsp::SpectrumAnalyser analyser;
        double sampleRate = 0.0;
        Levels levels = quiet();
    };

    ShownDevice& device;
    std::unique_ptr<ShownDevice> other;
    std::array<Line, 3> lines;
    std::vector<dsp::AudioTap::Frame> frames;
    bool isActive = false;

    static Levels quiet()                               { Levels l; l.fill (floor); return l; }
    void connect (Line&, dsp::AudioTap*);
    bool read (Line&);
};
}
