#include "TapReader.h"
#include <array>
#include <map>

namespace daw::ui
{
struct TapReader::Source
{
    // Three quarters of a power of two, so that a device can also send its frames in groups of three.
    static constexpr std::size_t capacity = 24576;

    dsp::AudioTap* tap;
    std::vector<dsp::AudioTap::Frame> kept = std::vector<dsp::AudioTap::Frame> (capacity);
    std::size_t written = 0;

    void pull()
    {
        if (! tap->isActive()) tap->setActive (true);
        std::array<dsp::AudioTap::Frame, 1024> frames;
        while (const auto count = tap->take (frames))
            for (std::size_t i = 0; i < count; ++i) kept[written++ % capacity] = frames[i];
    }
};

std::shared_ptr<TapReader::Source> TapReader::sourceOf (dsp::AudioTap* tap)
{
    static std::map<dsp::AudioTap*, std::weak_ptr<Source>> known;
    std::erase_if (known, [] (auto& entry) { return entry.second.expired(); });
    if (const auto existing = known[tap].lock()) return existing;

    auto made = std::make_shared<Source> (Source { tap });
    known[tap] = made;
    return made;
}

TapReader::TapReader (std::function<dsp::AudioTap*()> f) : find (std::move (f)) {}
TapReader::~TapReader()                                 { leave(); }

void TapReader::leave()
{
    // The last one turns it off, unless the device is gone and the tap with it.
    if (source != nullptr && source.use_count() == 1 && find() == source->tap) source->tap->setActive (false);
    source = nullptr;
}

std::span<const dsp::AudioTap::Frame> TapReader::take()
{
    taken.clear();
    auto* tap = find();
    if (tap == nullptr) { source = nullptr; return {}; }

    if (source == nullptr || source->tap != tap)
    {
        source = sourceOf (tap);
        source->pull();
        position = source->written;
        return {};
    }

    source->pull();
    if (source->written - position > Source::capacity) position = source->written - Source::capacity;
    for (; position < source->written; ++position) taken.push_back (source->kept[position % Source::capacity]);
    return taken;
}
}
