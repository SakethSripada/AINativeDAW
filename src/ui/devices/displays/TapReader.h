#pragma once

#include "dsp/core/AudioTap.h"
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace daw::ui
{
/** Listens to what a device sends for drawing. A tap has room for one reader, but a device can be seen in the chain
    and in its window at once, so all readers of a tap share one that takes from it, and each gets everything. For
    the message thread. */
class TapReader
{
public:
    /** `find` says which tap to listen to now: undo can put another device in the place of the first, whose tap went
        with it. Null while there is none. */
    explicit TapReader (std::function<dsp::AudioTap*()> find);
    ~TapReader();

    /** What has come since the last time, or since it began to listen. Valid until the next call. */
    std::span<const dsp::AudioTap::Frame> take();

private:
    struct Source;
    static std::shared_ptr<Source> sourceOf (dsp::AudioTap*);

    const std::function<dsp::AudioTap*()> find;
    std::shared_ptr<Source> source;
    std::size_t position = 0;                           // in all that the source has taken
    std::vector<dsp::AudioTap::Frame> taken;

    void leave();
};
}
