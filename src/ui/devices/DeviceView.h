#pragma once

#include "ui/devices/ParameterControls.h"

namespace daw::ui
{
/** Controls for parameters of one device. Whoever derives from this names the parameters and
    says where each goes; the group makes the controls and keeps them up to date. */
class ControlGroup : public juce::Component
{
public:
    explicit ControlGroup (ShownDevice&);
    ~ControlGroup() override;

    /** Once per frame while it is showing. Overrides call this and then look at their drawings. */
    virtual void refresh();

    void paint (juce::Graphics&) override;

protected:
    ShownDevice& device;

    struct Named { std::string_view id; const char* label; };

    void addKnobs (std::initializer_list<Named>);
    void addChoice (std::string_view id, const char* label = "");
    void addSwitch (std::string_view id, const char* label);
    void addSegments (std::string_view id);
    void addSlider (std::string_view id, const char* label);
    void add (std::unique_ptr<ParameterControl>);       // one of the device's own

    ParameterControl& control (std::string_view id) const;
    const std::vector<std::unique_ptr<ParameterControl>>& all() const       { return controls; }
    ParameterKnob& knob (std::string_view id) const     { return dynamic_cast<ParameterKnob&> (control (id)); }
    void setUsed (std::string_view id, bool isUsed)     { control (id).setEnabled (isUsed); }

    /** Side by side from the left with the same space for each; "" leaves a place empty. */
    void placeKnobs (juce::Rectangle<int> row, std::initializer_list<std::string_view>);
    void place (std::string_view id, juce::Rectangle<int> area)     { control (id).setBounds (area); }
    /** Side by side with equal widths and a gap between them, up to both ends of the row. */
    void shareRow (juce::Rectangle<int> row, const std::vector<std::string>& ids, int gap = size::gap);

    /** A small heading over some controls. Call from resized(), after clearHeadings(). */
    void addHeading (const char* text, juce::Rectangle<int> area)   { headings.push_back ({ text, area }); }
    void clearHeadings()                                { headings.clear(); }
    static constexpr int headingHeight = 16;

    /** Of the arcs. Followed in refresh(), because a view can show another band, or a track be given another color. */
    virtual juce::Colour knobColor() const              { return device.color(); }

private:
    std::vector<std::unique_ptr<ParameterControl>> controls;
    juce::Colour arcColor;
    struct Heading { const char* text; juce::Rectangle<int> area; };
    std::vector<Heading> headings;
};

/** The body of a device in the chain. */
class DeviceView : public ControlGroup
{
public:
    explicit DeviceView (std::unique_ptr<ShownDevice> d) : ControlGroup (*d), shown (std::move (d)) {}

    /** The width it wants. Views are at least `height` high, and drawings grow with more. */
    virtual int idealWidth() const = 0;
    static constexpr int height = 270, margin = 8, columnGap = 24;

    /** Escape takes back a drag. */
    virtual bool cancelDrag();

private:
    std::unique_ptr<ShownDevice> shown;
};

/** The view that was made for a built-in device, or else a list of all its parameters. */
std::unique_ptr<DeviceView> createDeviceView (Workspace&, const DeviceItem&);
}
