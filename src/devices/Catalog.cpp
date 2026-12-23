#include "Catalog.h"
#include "dsp/devices/utility/UtilityDevice.h"

namespace daw::devices
{
namespace
{
template <class Device>
std::unique_ptr<dsp::Processor> make()      { return std::make_unique<Device>(); }

std::vector<DeviceType>& types()
{
    static std::vector<DeviceType> list
    {
        { "utility", "Utility", "Gain, stereo width, bass to mono, phase and channel swap", make<dsp::UtilityDevice> }
    };

    return list;
}
}

const std::vector<DeviceType>& catalog()    { return types(); }
void addType (const DeviceType& type)       { types().push_back (type); }

const DeviceType* findType (std::string_view id)
{
    for (auto& type : types())
        if (type.id == id) return &type;

    return nullptr;
}
}
