#pragma once

#include "engine/TrackRender.h"
#include <functional>

namespace daw::commands
{
/** The sounds that a script needs rendered before it can run. Rendering takes long, so it isn't done while the
    script changes the project: first the script runs on a copy that only collects what is needed, then all of
    that is rendered elsewhere, and then the script runs on the project and is given the files in the same order.
    See RenderJobs. */
class Renders
{
public:
    struct Sound { juce::File file; double seconds = 0; float peak = 0; };

    /** Makes one file. On a thread of its own. */
    using Work = std::function<Status (const std::atomic<bool>& isCanceled, std::atomic<float>& progress, Sound&)>;

    struct Order
    {
        std::string what;                               // says exactly what is asked for, to be recognized the second time
        Sound sound;
        Work work;
        std::vector<int> tracks {};                     // that have a part in it
        std::vector<int> neutral {};                    // those of them whose faders have none
    };

    std::vector<Order> orders;

    bool isCollecting() const                           { return ! isRendered; }

    /** From now on the files are handed out. */
    void handOut()                                      { isRendered = true; next = 0; }

    void collect (Order o)                              { orders.push_back (std::move (o)); }

    Result<Sound> take (const std::string& what)
    {
        if (next >= orders.size() || orders[next].what != what) return Error { "the song has changed meanwhile, so the recording doesn't fit it any more; do it again" };
        return orders[next++].sound;
    }

    /** A name in the folder that neither a file nor another order has. */
    juce::File nameIn (const juce::File& folder, const juce::String& name) const
    {
        const auto isTaken = [&] (const juce::File& f) { return f.exists() || std::ranges::any_of (orders, [&] (auto& o) { return o.sound.file == f; }); };
        auto file = folder.getChildFile (name + ".wav");
        for (int i = 2; isTaken (file); ++i) file = folder.getChildFile (name + " " + juce::String (i) + ".wav");
        return file;
    }

private:
    bool isRendered = false;
    std::size_t next = 0;
};
}
