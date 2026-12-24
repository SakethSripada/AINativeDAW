#pragma once

#include "devices/SampleLoader.h"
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

    std::string_view category {};                  // "Synth", "Dynamics": the heading over it in lists
    std::string_view searchWords {};               // what people call such a thing, besides its name

    /** For devices that play a sample file. See SampleLoader::Prepare. */
    SampleLoader::Prepare prepareSample = nullptr;

    std::string_view oldId {};                     // as in dsp::ParameterInfo

    DeviceType storedAs (std::string_view old) const
    {
        auto type = *this;
        type.oldId = old;
        return type;
    }

    std::string_view storedId() const              { return oldId.empty() ? id : oldId; }
};

const std::vector<DeviceType>& catalog();

/** By the id, or the one that projects are saved with. */
const DeviceType* findType (std::string_view id);

/** Also accepts the name, or part of the id if only one device has it: "808" for bass808. */
const DeviceType* findTypeByName (std::string_view text);

/** The devices whose name, description or search words have all these words, or words that begin with them: "noise gate", "chorus". */
std::vector<const DeviceType*> findTypesFor (std::string_view words);

/** For tests. Call before the engine is created. */
void addType (const DeviceType&);
}
