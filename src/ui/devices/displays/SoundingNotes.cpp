#include "SoundingNotes.h"
#include "devices/DevicePlugin.h"

namespace daw::ui
{
namespace
{
constexpr double longestGap = 0.5;                  // seconds between two frames, after which the drawing was hidden
}

bool SoundingNotes::update (const ShownDevice& device, double seconds)
{
    isAnyNew = false;
    auto* builtIn = device.builtIn();
    const bool isOther = std::exchange (source, builtIn) != builtIn;
    const double gap = seconds - std::exchange (lastLook, seconds);
    if (isOther || gap > longestGap) strikes.clear();
    if (builtIn == nullptr) return ! std::exchange (notes, {}).empty();

    const auto& keys = builtIn->playedKeys();
    const bool isFirstLook = strikes.empty();
    strikes.resize ((std::size_t) devices::PlayedKeys::numKeys);
    const bool hadNotes = ! notes.empty();

    for (int k = 0; k < devices::PlayedKeys::numKeys; ++k)
    {
        const auto now = keys.at (k);
        const bool isNew = std::exchange (strikes[(std::size_t) k], now.strikes) != now.strikes && ! isFirstLook;
        const auto known = std::ranges::find (notes, k, &Note::key);

        if (isNew)
        {
            if (known != notes.end()) notes.erase (known);
            notes.push_back ({ k, now.velocity, now.isHeld, seconds, seconds });
            isAnyNew = true;
        }
        else if (known != notes.end() && std::exchange (known->isHeld, now.isHeld) && ! now.isHeld) known->released = seconds;
    }

    for (auto& n : notes)
    {
        n.age = seconds - n.struck;
        if (n.isHeld) n.released = seconds;
        n.sinceRelease = seconds - n.released;
    }

    std::erase_if (notes, [this] (auto& n) { return ! n.isHeld && n.age > longest && n.sinceRelease > longest; });
    return hadNotes || ! notes.empty();
}

//==============================================================================
void PlayingByMouse::play (int key, int velocity)
{
    if (playing == key) return;
    release();
    const int track = device.workspace.scene.channelOf (device.number);
    if (track <= 0) return;
    device.workspace.transport.audition (track, key, velocity, Transport::Audition::held);
    playing = key;
}

void PlayingByMouse::release()
{
    if (std::exchange (playing, std::nullopt)) device.workspace.transport.endAudition();
}
}
