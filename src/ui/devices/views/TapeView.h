#pragma once

#include "dsp/devices/tape/TapeDevice.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** What the medium does to quiet sound at each frequency, without the wavering and the noises. */
class TapeTone final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

private:
    static constexpr float range = 18.0f;                   // dB up and down

    double gainAt (double hz) const;
    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

/** The last seconds of the motor: a line for the pitch, and gaps where the head loses contact. */
class TapeMotion final : public DeviceDisplay
{
public:
    explicit TapeMotion (ShownDevice& d) : DeviceDisplay (d)    {}
    ~TapeMotion() override                                  { connect (false); }

    void refresh() override;
    void resized() override;

private:
    static constexpr float seconds = 4.0f, mostCents = 30.0f;

    struct Column { float cents = 0.0f, contact = 1.0f; };

    dsp::AudioTap* tap = nullptr;
    std::vector<Column> columns;                            // a ring with the oldest at `next`
    std::size_t next = 0;
    Column current;
    int numInColumn = 0;

    void connect (bool shouldListen);
    void draw (juce::Graphics&) override;
};

class TapeView final : public DeviceView
{
public:
    explicit TapeView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 760; }
    void refresh() override;
    void resized() override;

private:
    TapeTone tone { device };
    TapeMotion motion { device };
};
}
