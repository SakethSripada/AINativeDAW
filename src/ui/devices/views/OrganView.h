#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** The nine drawbars, which are pulled down to make their overtone louder. */
class DrawbarDisplay final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

private:
    static constexpr int numDrawbars = 9;
    static constexpr float slotTop = 20.0f, knobHeight = 22.0f;
    float cellWidth() const                 { return (float) getWidth() / (float) numDrawbars; }
    float travel() const                    { return (float) getHeight() - slotTop - knobHeight - 20.0f; }
    static std::string idOf (int bar)       { return "drawbar" + std::to_string (bar + 1); }
    juce::Rectangle<float> knobOf (int bar) const;

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class OrganView final : public DeviceView
{
public:
    explicit OrganView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 770; }
    void refresh() override;
    void resized() override;

private:
    DrawbarDisplay bars { device };
};
}
