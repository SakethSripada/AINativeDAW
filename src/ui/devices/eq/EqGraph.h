#pragma once

#include "EqSpectrum.h"
#include "ui/controls/ValueControl.h"
#include "ui/devices/FrequencyAxis.h"
#include "ui/devices/displays/PictureLayer.h"

namespace daw::ui
{
/** The curve of an equalizer over the live spectrum, with a handle for every band and what the ranges are called.
    The grid and the bands are kept as a picture, because while it plays only the spectrum changes. */
class EqGraph final : public juce::Component, public HintSource, public KeepsPictures
{
public:
    explicit EqGraph (ShownDevice&);

    std::function<void()> onBandChosen;
    std::function<void (const juce::MouseEvent&, const juce::MouseWheelDetails&)> onWheel;      // over the current band

    int currentBand() const                             { return current; }         // from 0, or -1
    void setCurrentBand (int);
    int decibelRange() const                            { return range; }
    void setDecibelRange (int r)                        { range = r; ground.invalidate(); isStale = true; }
    EqSpectrum& spectrum()                              { return sound; }

    /** The parameter of a band: "b3.freq". */
    static std::string idOf (int band, const char* parameter)   { return "b" + std::to_string (band + 1) + "." + parameter; }
    static juce::Colour colorOf (int band);

    /** A range of the ear by the name people have for it. */
    struct Zone { const char* name; double from, to; };
    static const std::array<Zone, 6>& zones();
    static int zoneOf (double hz);

    /** The bands that are in use, in the order of their numbers. */
    std::vector<int> usedBands() const;
    /** A band that changes nothing yet, in the widest gap that the others leave. */
    void addBand();

    /** In the chain it is drawn smaller, with fewer numbers. */
    void setSmall (bool);

    /** Once per frame while it is showing. */
    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override                             { isStale = true; ground.invalidate(); }
    void release() override                             { ground.release(); curves.release(); sound.stop(); }
    void visibilityChanged() override                   { if (! isVisible()) sound.stop(); }

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    using Curve = std::vector<float>;                   // decibels, one for every `step` pixels
    static constexpr int step = 2;

    /** A press on a handle, on the curve or on a peak, and what it has become since. */
    struct Grab
    {
        int band = -1;
        bool isNew = false, isListening = false;
        dsp::eq::BandSettings start;
        juce::Point<float> last, moved;                 // moved counts a fine drag as a tenth
    };

    ShownDevice& device;
    EqSpectrum sound;
    std::vector<float> values;
    std::array<dsp::eq::BandSettings, dsp::eq::numBands> bands;
    std::array<float, dsp::eq::numBands> dynamicGain {};
    std::array<Curve, dsp::eq::numBands> bandCurves;
    Curve total;
    int range = 18, current = -1, hovered = -1;
    bool isStale = true, isSmall = false;
    std::optional<Grab> grab;
    PictureLayer ground, curves;
    juce::Path sumLine, sumLight;                       // of all bands together, as outlines to fill

    std::optional<juce::Point<float>> restingAt;        // the pointer, over the spectrum
    double restingSince = 0.0;
    std::vector<int> peaks;                             // bins with a label

    float yOf (double decibels) const                   { return (float) getHeight() * (0.5f - 0.5f * (float) decibels / (float) range); }
    double decibelsAt (float y) const                   { return (0.5 - y / getHeight()) * 2.0 * range; }
    float levelY (float level) const                    { return juce::jmap (juce::jlimit (-90.0f, 0.0f, level), -90.0f, 0.0f, (float) getHeight(), 8.0f); }
    FrequencyAxis axis() const                          { return { (float) getWidth() }; }

    bool exists (int band) const;
    juce::Point<float> handleOf (int band) const;
    int bandAt (juce::Point<float>) const;
    int freeBand() const;
    int peakAt (juce::Point<float>) const;              // a bin, or -1
    bool isOnCurve (juce::Point<float>) const;

    void updateCurves();
    void findPeaks();
    void clearPeaks();
    void startNewBand (double hz, double gain, double q, juce::Point<float> at);
    std::vector<ShownDevice::Value> valuesOf (int band, const dsp::eq::BandSettings&) const;
    void removeBand (int band);
    void showBandMenu (int band);

    juce::Path pathOf (const Curve&, bool isClosed) const;
    juce::Path pathOf (const SpectrumLevels&) const;
    void paintGround (juce::Graphics&) const;
    void paintCurves (juce::Graphics&) const;
    void paintHandle (juce::Graphics&, int band) const;
    void paintPeaks (juce::Graphics&) const;
};
}
