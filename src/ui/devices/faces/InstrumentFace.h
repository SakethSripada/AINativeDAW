#pragma once

#include "ui/devices/displays/KeysDisplay.h"
#include "ui/devices/faces/DeviceFace.h"
#include "ui/devices/sampled/SoundPicker.h"
#include "ui/devices/sampled/StageDisplay.h"

namespace daw::ui
{
/** A recorded instrument on its stage. Some knobs belong to what the sound's maker left to the player, such as its
    microphones, and have names from the sound. */
class InstrumentFace final : public DeviceFace
{
public:
    explicit InstrumentFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 880, 570 }; }
    int dockedWidth() const override                    { return 540; }
    void refresh() override;

    SoundPicker& sounds()                               { return picker; }

private:
    SoundPicker picker { device };
    StageDisplay stage { device, picker };
    KeysDisplay keys { device, 24, 108 };
    std::vector<std::string> controls;                  // the names that the sound gives to its own

    void showControls();
    void putRow (juce::Rectangle<int> row, Knob::Size);
    void layOut (Page, juce::Point<int>) override;
};
}
