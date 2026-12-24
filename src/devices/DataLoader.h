#pragma once

#include "base/Result.h"
#include "dsp/Processor.h"
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>

namespace daw::devices
{
/** Gives a device its texts: curves, patterns, lists and files (see dsp::DataInfo). They are
    prepared on a worker, or before that when somebody asks whether a text is right. Message thread. */
class DataLoader
{
public:
    /** The device has its defaults when this returns. */
    explicit DataLoader (std::shared_ptr<dsp::Processor>);
    ~DataLoader();

    /** Gives the text as the project should store it, or fails with what is wrong with it. What it prepares is
        kept for a load() that follows. */
    Result<std::string> check (std::size_t index, const std::string& text);

    /** Replaces what was loaded before, once it is ready. A text that is wrong gives the default. */
    void load (std::size_t index, const std::string& text);

    /** What was wrong with the text that is in the project, such as a file that has gone. */
    std::string error (std::size_t index) const;

    /** Goes up with every text the device is given. Any thread. */
    int numLoaded() const                               { return shared->numLoaded.load (std::memory_order_acquire); }

    /** For rendering, which must not start before everything is there. */
    void waitUntilLoaded() const;

private:
    struct Slot
    {
        int generation = 0;                             // of the newest request
        bool isLoading = false;
        std::string error;
    };

    struct Shared
    {
        std::shared_ptr<dsp::Processor> device;         // also kept by jobs, which may outlive the plugin
        mutable std::mutex mutex;                       // held while installing, so one thread does so at a time
        mutable std::condition_variable finished;
        std::vector<Slot> slots;
        std::atomic<int> numLoaded { 0 };

        void install (std::size_t index, int generation, dsp::DataResult);
    };

    struct Checked
    {
        std::size_t index = 0;
        std::string text;
        dsp::DataResult result;
    };

    std::shared_ptr<Shared> shared = std::make_shared<Shared>();
    std::optional<Checked> checked;
};
}
