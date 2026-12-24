#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/StepRows.h"

namespace daw::ui
{
class StepEffectsView final : public DeviceView
{
public:
    explicit StepEffectsView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 760; }
    void refresh() override;
    void resized() override;

private:
    StepRows rows { device };
};
}
