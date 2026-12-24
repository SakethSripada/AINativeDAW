#pragma once

#include "ui/devices/ParameterText.h"
#include "ui/devices/ShownDevice.h"

namespace daw::ui
{
/** A drawing of what a device does, with points to drag. Subclasses say where the points are
    and which parameters they move; the drawing follows the parameters. */
class DeviceDisplay : public juce::Component, public HintSource
{
public:
    explicit DeviceDisplay (ShownDevice&);

    /** Once per frame while it is showing. Repaints if a parameter has changed. */
    virtual void refresh();

    void paint (juce::Graphics&) final;
    void resized() override                                 { isStale = true; }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

protected:
    /** What one direction of a drag sets: the parameter, and its value at a position. */
    struct Axis
    {
        std::string id;
        std::function<double (float)> valueAt;
    };

    struct Handle
    {
        juce::String name;
        juce::Point<float> at;
        Axis x, y;                          // either may be left out
        bool isLine = false;                // a marker as high as the drawing, instead of a point

        /** Instead of the axes' own, where each of the two values depends on both directions. */
        std::function<juce::Point<double> (juce::Point<float>)> valuesAt {};
    };

    ShownDevice& device;

    float value (std::string_view id) const                 { return device.value (id); }
    std::string idOf (std::string_view prefix, std::string_view id) const       { return std::string (prefix) + std::string (id); }

    virtual void valuesChanged()                            {}
    virtual std::vector<Handle> handles() const             { return {}; }
    virtual void draw (juce::Graphics&) = 0;                // on a well, below the handles

    /** A press where there is no handle. */
    virtual void press (const juce::MouseEvent&)            {}

private:
    std::vector<float> values;
    bool isStale = true;
    juce::String hovered;

    struct Drag { Handle start; juce::Point<float> last, moved; };
    std::optional<Drag> drag;

    std::optional<Handle> handleAt (juce::Point<float>) const;
    std::optional<Handle> named (const juce::String&) const;
    juce::String describe (const Handle&) const;
};

/** Fractions of a parameter's range along a length of pixels. */
struct ParameterAxis
{
    ParameterAxis (const ShownDevice& d, std::string_view id) : range (parameterSpec (d.info (d.indexOf (id)), {}).range) {}

    juce::NormalisableRange<double> range;

    float fractionOf (double value) const                   { return (float) range.convertTo0to1 (range.getRange().clipValue (value)); }
    double valueAt (float fraction) const                   { return range.convertFrom0to1 (juce::jlimit (0.0, 1.0, (double) fraction)); }
};
}
