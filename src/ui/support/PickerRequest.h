#pragma once

#include <juce_graphics/juce_graphics.h>
#include <functional>
#include <optional>

namespace daw::ui
{
/** A row of Steps: a track of its own, or one key of a kit that plays all its drums on one track. */
struct DrumRow
{
    int track = 0;
    std::optional<int> pitch {};
    bool operator== (const DrumRow&) const = default;
};

/** What a sound, an effect or an input is to be chosen for. */
struct PickerRequest
{
    enum class What
    {
        sound,              // for a new track, below `track` and what belongs to it
        changeSound,        // of `track`, in place of what it plays now
        effect,             // on `track`, behind `afterDevice` if that isn't 0
        drum,               // for a new row in the group `track`, or for `drum` if that is given
        input               // to record from, on `track`
    };

    What what = What::sound;
    int track = 0, afterDevice = 0;
    std::optional<DrumRow> drum {};
    bool keepsView = false;                 // what is added is shown in a window, over the view that asked for it
    juce::Rectangle<int> from {};           // on the screen: what was clicked, to open beside it
    std::function<void()> onClosed {};      // whatever came of it
};
}
