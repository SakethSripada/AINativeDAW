#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/PlayedNote.h"

namespace daw::ui
{
/** A bar, bell or string with the mallet or finger where it strikes, which can be moved along it. Up and
    down makes it harder. Below, the tones that a note has then. */
class StrikeDisplay final : public PlayedNote
{
public:
    explicit StrikeDisplay (ShownDevice& d) : PlayedNote (d, 60.0f) {}

private:
    static constexpr float pictureHeight = 84.0f, barY = 60.0f;
    bool isString() const;
    bool isRound() const;
    float middle() const                    { return (float) getWidth() * 0.5f; }
    float reach() const                     { return (float) getWidth() * 0.42f; }

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class MalletView final : public DeviceView
{
public:
    explicit MalletView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 780; }
    void refresh() override;
    void resized() override;

private:
    StrikeDisplay display { device };
};
}
