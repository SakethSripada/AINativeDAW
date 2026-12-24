#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/PlayedNote.h"

namespace daw::ui
{
/** A tine or reed from the side with the pickup before its end, which can be moved. Below it, the tones
    that a note has with it there. */
class PickupDisplay final : public PlayedNote
{
public:
    explicit PickupDisplay (ShownDevice& d) : PlayedNote (d, 48.0f) {}

private:
    static constexpr float pictureHeight = 84.0f;
    float tipX() const                      { return (float) getWidth() * 0.55f; }
    float restY() const                     { return pictureHeight * 0.42f; }
    juce::Point<float> pickup() const;

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class EpianoView final : public DeviceView
{
public:
    explicit EpianoView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 890; }
    void refresh() override;
    void resized() override;

private:
    PickupDisplay display { device };
};
}
