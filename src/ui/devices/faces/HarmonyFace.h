#pragma once

#include "ui/devices/displays/HarmonyStage.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** The singers on their stage, and below it a column for each voice. */
class HarmonyFace final : public DeviceFace
{
public:
    explicit HarmonyFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 840, 560 }; }
    int dockedWidth() const override                    { return 680; }
    bool isOnSimplePage (std::string_view id, const std::vector<std::string>& shown) const override;
    void refresh() override;

private:
    HarmonyStage stage { device };

    void layOut (Page, juce::Point<int>) override;
    /** The voices side by side, with a switch over some of their settings. */
    void layOutVoices (juce::Rectangle<int> area, std::initializer_list<dsp::harmony::Voice>);
};
}
