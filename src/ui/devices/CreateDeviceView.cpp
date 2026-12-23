#include "ui/devices/GenericView.h"
#include "ui/devices/plugins/PluginView.h"

namespace daw::ui
{
std::unique_ptr<DeviceView> createDeviceView (Workspace& workspace, const DeviceItem& item)
{
    auto device = std::make_unique<ShownDevice> (workspace, item.number);
    if (dynamic_cast<te::ExternalPlugin*> (device->plugin()) != nullptr) return std::make_unique<PluginView> (std::move (device));
    if (device->builtIn() == nullptr || device->builtIn()->type() == nullptr) return nullptr;

    return std::make_unique<GenericView> (std::move (device));
}
}
