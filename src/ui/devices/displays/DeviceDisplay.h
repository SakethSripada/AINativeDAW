#pragma once

#include "ui/devices/ParameterText.h"
#include "ui/devices/ShownDevice.h"
#include "ui/devices/displays/PictureLayer.h"

namespace daw::ui
{
/** A drawing of what a device does, with points to drag. Subclasses say where the points are
    and which parameters they move; the drawing follows the parameters.

    One that moves while it plays draws in three layers, because the wide light in the glass is what takes long:
      drawGround   the grid and labels. Kept with the glass until the size changes
      drawShape    what the settings look like. Kept until one of them changes
      draw         what moves, painted each time
    It asks for the first two with keepLayers(); one that stands still only needs draw(). */
class DeviceDisplay : public juce::Component, public HintSource, public KeepsPictures
{
public:
    explicit DeviceDisplay (ShownDevice&);

    /** Once per frame while it is showing. Repaints if a parameter has changed. */
    virtual void refresh();

    /** What it shows, for one that stands among others: a word, and what is chosen there. */
    void setTitle (const juce::String& name, const juce::String& now = {});
    static constexpr int titleHeight = 24;

    void paint (juce::Graphics&) final;
    void resized() override                                 { isStale = true; ground.invalidate(); shape.invalidate(); }
    void release() override                                 { ground.release(); shape.release(); }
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
        bool isLevel = false;               // a line across the drawing, which the subclass draws

        /** The place that stands for its value, if it is drawn beside it to keep it in reach. Drags count from there. */
        std::optional<juce::Point<float>> exact {};

        /** Instead of the axes' own, where each of the two values depends on both directions. */
        std::function<juce::Point<double> (juce::Point<float>)> valuesAt {};

        float reach = 12.0f;                // how far from it one can still take hold of it
        bool isDrawn = true;                // false if the subclass draws something else to take hold of
    };

    ShownDevice& device;

    float value (std::string_view id) const                 { return device.value (id); }
    std::string idOf (std::string_view prefix, std::string_view id) const       { return std::string (prefix) + std::string (id); }

    virtual void valuesChanged()                            {}
    virtual std::vector<Handle> handles() const             { return {}; }
    /** One without a shape saves copying an empty picture in each frame. */
    void keepLayers (float glowOfGlass = 0.15f, bool withShape = true)      { hasLayers = true; hasShape = withShape; glow = glowOfGlass; }
    virtual void drawGround (juce::Graphics&)               {}
    virtual void drawShape (juce::Graphics&)                {}
    virtual void draw (juce::Graphics&) = 0;                // below the handles
    /** For a shape that also follows something besides the settings, once that has changed. */
    void renewShape()                                       { shape.invalidate(); repaint(); }

    /** Draws a part that moves by itself. While several areas are painted at once, a shape takes as long as all of them
        together would, unless it is kept to its own. */
    template <class Draw>
    static void within (juce::Graphics& g, juce::Rectangle<float> area, Draw&& drawPart)
    {
        const juce::Graphics::ScopedSaveState state (g);
        if (g.reduceClipRegion (area.getSmallestIntegerContainer())) drawPart();
    }

    /** The handle that is held or under the pointer; empty without one. */
    juce::String currentHandle() const                      { return drag ? drag->start.name : hovered; }

    bool hasTitle() const                                   { return title.isNotEmpty(); }

    /** A press where there is no handle. */
    virtual void press (const juce::MouseEvent&)            {}

private:
    std::vector<float> values;
    bool isStale = true, hasLayers = false, hasShape = true;
    float glow = 0.15f;
    PictureLayer ground, shape;
    juce::String hovered, title, subtitle;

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

/** Frees the pictures of all displays in a view that has gone out of sight. */
void releaseDisplays (juce::Component&);
}
