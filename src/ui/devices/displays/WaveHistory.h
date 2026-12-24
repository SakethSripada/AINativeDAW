#pragma once

#include "DeviceDisplay.h"
#include "dsp/devices/EffectFrame.h"

namespace daw::ui
{
/** The last seconds of the sound: grey as it came in, and over it in colour as it went out, so
    that what was taken away stays grey. A line shows by how much the level changed. */
class WaveHistory : public DeviceDisplay
{
public:
    struct Options
    {
        const char* title;                              // of the number
        float mostDb = 24.0f;                           // of change; fills the height, or half of it if it goes both ways
        bool goesBothWays = false;
        std::optional<std::size_t> reductionMeter {};   // otherwise the change is read off the waves
    };

    WaveHistory (ShownDevice& d, Options o) : DeviceDisplay (d), options (o)     {}
    ~WaveHistory() override                             { connect (false); }

    void refresh() override;
    void resized() override;

    /** What the number says, in decibels: the most in what is shown. */
    float change() const;

protected:
    /** Applied to the sound that came in, for devices that turn it up before they change it. */
    virtual float inputGain() const                     { return 1.0f; }

    float middle() const                                { return (float) getHeight() * 0.5f; }
    float heightOf (float amplitude) const              { return amplitude * (middle() - 3.0f); }

    void draw (juce::Graphics&) override;

private:
    struct Range
    {
        float low = 0.0f, high = 0.0f;
        void add (float x)                              { low = juce::jmin (low, x); high = juce::jmax (high, x); }
        float peak() const                              { return juce::jmax (-low, high); }
    };

    struct Column { Range before, after; float change = 0.0f; };
    static constexpr float seconds = 3.0f, columnWidth = 2.0f;

    const Options options;
    dsp::AudioTap* tap = nullptr;
    std::vector<dsp::AudioTap::Frame> frames;
    std::vector<Column> columns;                        // a ring with the oldest at `next`
    std::size_t next = 0;
    Column current;
    int numInColumn = 0, quietColumns = 0;

    void connect (bool shouldListen);
    bool read();
    bool finishColumn();
};
}
