#pragma once

#include "dsp/Processor.h"
#include <string>
#include <vector>

/** The instruments and effects that come with the application. */
namespace daw::devices
{
struct DeviceType
{
    std::string_view id, name;
    std::string_view description;               // one sentence, shown in the browser and to agents
    std::unique_ptr<dsp::Processor> (*create)();
};

const std::vector<DeviceType>& catalog();
const DeviceType* findType (std::string_view id);

/** For tests. Call before the engine is created. */
void addType (const DeviceType&);
}
