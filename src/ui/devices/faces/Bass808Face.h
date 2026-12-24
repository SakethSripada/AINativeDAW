#pragma once

#include "ui/devices/displays/BassHit.h"
#include "ui/devices/displays/EnvelopeEditor.h"
#include "ui/devices/displays/KeysDisplay.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
class Bass808Face final : public DeviceFace
{
public:
    explicit Bass808Face (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 880, 570 }; }
    int dockedWidth() const override                    { return 460; }
    void refresh() override;

private:
    BassHit hit { device };
    EnvelopeEditor level { device, { {}, "attack", "hold", "decay", {}, "release", {}, {} } };
    KeysDisplay keys { device, 24, 84 }, fewKeys { device, 24, 59 };

    void layOut (Page, juce::Point<int>) override;
};
}
