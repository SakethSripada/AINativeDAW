#pragma once

#include "ui/devices/displays/MovementDisplay.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** Chorus, flanger, phaser and their relatives. In the chain and on the simple page it has only the controls that the
    chosen type uses. */
class ModulationFace final : public DeviceFace
{
public:
    explicit ModulationFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 820, 560 }; }
    int dockedWidth() const override                    { return 620; }
    void refresh() override;

private:
    MovementDisplay display { device };
    ParameterChoice typeMenu { device, "type", {} };    // in the chain, where the ten words have no room
    int arranged = -1;                                  // the type and switches that the controls stand for

    int arrangement() const;
    bool uses (std::string_view id) const;
    void layOut (Page, juce::Point<int>) override;
    void layOutAll();
};
}
