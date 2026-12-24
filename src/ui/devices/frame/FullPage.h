#pragma once

#include "ui/devices/DeviceView.h"

namespace daw::ui
{
/** Every setting of a device that has no full page of its own, in groups that come from the names in its table: what
    is before the point in an id, or the first word if several share it. Scrolls if there are more than fit. */
class FullPage final : public DeviceView
{
public:
    /** Leaves out what the frame around it has. */
    FullPage (std::unique_ptr<ShownDevice>, std::vector<std::string_view> elsewhere);

    int idealWidth() const override                     { return 760; }
    void refresh() override;
    void resized() override;

    struct Entry { std::string id; juce::String label; };
    struct Group { juce::String title; std::vector<Entry> entries; };

    /** The settings of a device in groups, in the order of its table. */
    static std::vector<Group> groupsOf (const ShownDevice&, const std::vector<std::string_view>& elsewhere);

private:
    /** The groups on their darker fields. */
    class Content final : public ControlGroup
    {
    public:
        Content (ShownDevice&, std::vector<Group>);
        int arrange (int width);                        // returns the height
        void refreshIn (juce::Rectangle<int> visible);
        void paint (juce::Graphics&) override;

    private:
        std::vector<Group> groups;
        std::vector<juce::Rectangle<int>> areas;
    };

    juce::Viewport viewport;
    Content content;
};
}
