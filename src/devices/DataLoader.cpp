#include "DataLoader.h"
#include "devices/SampleLoader.h"

namespace daw::devices
{
DataLoader::DataLoader (std::shared_ptr<dsp::Processor> device)
{
    shared->slots.resize (device->data().size());
    shared->device = std::move (device);

    for (std::size_t i = 0; i < shared->slots.size(); ++i)
        shared->install (i, 0, shared->device->prepareData (i, {}));
}

DataLoader::~DataLoader()
{
    const std::scoped_lock hold (shared->mutex);
    for (auto& slot : shared->slots) ++slot.generation;         // jobs that are still running have nobody to work for
}

Result<std::string> DataLoader::check (std::size_t index, const std::string& text)
{
    auto result = shared->device->prepareData (index, text);
    if (result.data == nullptr) return Error { result.error.empty() ? "it can't be read" : result.error };
    auto stored = result.text.empty() ? text : result.text;
    checked = { index, stored, std::move (result) };
    return stored;
}

void DataLoader::load (std::size_t index, const std::string& text)
{
    int generation;

    {
        const std::scoped_lock hold (shared->mutex);
        auto& slot = shared->slots[index];
        slot.isLoading = true;
        generation = ++slot.generation;
    }

    if (checked && checked->index == index && checked->text == text)
    {
        shared->install (index, generation, std::move (checked->result));
        checked.reset();
        return;
    }

    loaderThreads().addJob ([shared = shared, index, text, generation]
    {
        shared->install (index, generation, shared->device->prepareData (index, text));
    });
}

void DataLoader::Shared::install (std::size_t index, int generation, dsp::DataResult result)
{
    auto error = result.data != nullptr ? std::string() : result.error.empty() ? std::string ("it can't be read") : result.error;
    if (result.data == nullptr) result = device->prepareData (index, {});

    const std::scoped_lock hold (mutex);
    auto& slot = slots[index];
    if (slot.generation != generation) return;

    device->setData (index, std::move (result.data));
    numLoaded.fetch_add (1, std::memory_order_release);
    slot.error = std::move (error);
    slot.isLoading = false;
    finished.notify_all();
}

std::string DataLoader::error (std::size_t index) const
{
    const std::scoped_lock hold (shared->mutex);
    return shared->slots[index].error;
}

void DataLoader::waitUntilLoaded() const
{
    std::unique_lock hold (shared->mutex);
    shared->finished.wait (hold, [&] { return std::none_of (shared->slots.begin(), shared->slots.end(), [] (auto& s) { return s.isLoading; }); });
}
}
