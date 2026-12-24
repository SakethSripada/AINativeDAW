#pragma once

#include "dsp/control/PointCurve.h"
#include "ui/support/Hint.h"
#include "ui/theme/Theme.h"
#include <optional>

namespace daw::ui
{
/** Draws and edits a curve through points, for anything whose shape is written as a dsp::PointCurve.
    It knows nothing of devices: it reports each edit as begin, some changes and an end, so that the
    owner can make it one undo step, and shows what it is given. */
class CurveEditor final : public juce::Component, public HintSource
{
public:
    explicit CurveEditor (juce::String name, float lowest = -1.0f, float highest = 1.0f);

    std::function<void()> onBegin;
    std::function<void (const dsp::PointCurve&)> onChange;
    std::function<void (bool shouldKeep)> onEnd;
    std::function<juce::String (float)> print;                  // a value, which is a percentage unless this says otherwise

    void setCurve (const dsp::PointCurve&);                     // reports nothing, and waits while something is dragged
    const dsp::PointCurve& curve() const                        { return shown; }

    void setColour (juce::Colour c)                             { if (std::exchange (colour, c) != c) repaint(); }

    /** Into how many parts the grid divides the curve. Points rest on it, unless Alt is held. */
    void setGrid (int divisions)                                { grid = juce::jmax (1, divisions); repaint(); }
    int gridDivisions() const                                   { return grid; }

    bool isDragging() const                                     { return drag.has_value(); }
    void cancelDrag();                                          // takes back what the drag has changed

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override                 { repaint(); }
    void focusLost (FocusChangeType) override                   { selected.reset(); repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    /** Where a place and value are drawn. */
    juce::Point<float> positionOf (double place, float value) const;

private:
    using Points = std::vector<dsp::PointCurve::Point>;

    enum class Part { none, point, line };
    struct Hit { Part part = Part::none; std::size_t index = 0; bool operator== (const Hit&) const = default; };

    struct Drag
    {
        Hit hit;                                                // for `line`, the point that the line starts from
        Points before;
        bool isDrawing = false, hasChanged = false;
        int lastStep = -1;
    };

    const float low, high;
    dsp::PointCurve shown;
    juce::Colour colour = colour::on;
    int grid = 4;
    Hit hovered;
    std::optional<std::size_t> selected;
    std::optional<Drag> drag;

    static constexpr float margin = 8.0f;                       // so that points at the ends can be seen and reached

    Hit hitTest (juce::Point<float>) const;
    double placeAt (float x) const;
    float valueAt (float y) const;
    double snapped (double place, juce::ModifierKeys) const;

    void show (Points);                                         // and reports it
    void changeOnce (Points);
    void movePoint (const juce::MouseEvent&);
    void bendLine (const juce::MouseEvent&);
    void drawSteps (const juce::MouseEvent&);
    void addPoint (juce::Point<float>, juce::ModifierKeys);
    void removePoint (std::size_t);
    void showMenu (Hit);
    juce::String describe (std::size_t point) const;
};
}
