#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/WaveHistory.h"

namespace daw::ui
{
/** The waves of single hits before and after their attack and ring are changed. */
class TransientView final : public DeviceView
{
public:
    explicit TransientView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 520; }
    void refresh() override;
    void resized() override;

private:
    WaveHistory waves { device, { "Change", 18.0f, true } };
};
}
