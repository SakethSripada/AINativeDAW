#pragma once

#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/VocoderBands.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** The bands of the voice over what speaks with them. */
class VocoderFace final : public DeviceFace
{
public:
    explicit VocoderFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 840, 530 }; }
    int dockedWidth() const override                    { return 620; }
    bool isOnSimplePage (std::string_view id, const std::vector<std::string>& shown) const override;
    void refresh() override;

private:
    VocoderBands bands { device };
    SidechainChoice sidechain { device };

    void layOut (Page, juce::Point<int>) override;
};
}
