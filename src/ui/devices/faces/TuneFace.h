#pragma once

#include "ui/devices/displays/PitchTrace.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** The melody beside a piano, and how hard it is corrected. */
class TuneFace final : public DeviceFace
{
public:
    explicit TuneFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 840, 540 }; }
    int dockedWidth() const override                    { return 540; }
    void refresh() override;

private:
    PitchTrace trace { device };
    NoteKeys keys { device };

    void layOut (Page, juce::Point<int>) override;
};
}
