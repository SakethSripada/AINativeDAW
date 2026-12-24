#pragma once

#include "commands/Registry.h"
#include "dsp/Processor.h"

namespace daw::commands
{
/** One entry of device.set. */
struct Setting { std::string name, value; };

/** Reads "cutoff=800Hz; type=Low Pass; curve='0 0; 1 1'". A value with a semicolon, or with spaces
    at its ends, goes in quotes. */
Result<std::vector<Setting>> parseSettings (std::string_view);

/** A text of a built-in device as a property. The number is its place in Processor::data(). */
PropertyInfo textSetting (const dsp::DataInfo&, std::size_t index);

/** One of a built-in device's parameters as a property. */
PropertyInfo parameterSetting (const dsp::ParameterInfo&);

/** The audio file of a device that plays one. */
PropertyInfo sampleSetting();
}
