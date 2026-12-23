#pragma once

#include "ui/devices/DeviceView.h"

namespace daw::ui
{
/** Every parameter in columns, for a device that has no view of its own. */
class GenericView final : public DeviceView
{
public:
    explicit GenericView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override;
    void resized() override;

private:
    static constexpr int columnWidth = 190, rowHeight = 26, rows = (height - 2 * margin) / rowHeight;
};
}
