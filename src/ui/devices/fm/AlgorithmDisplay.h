#pragma once

#include "dsp/devices/fm/FmParameters.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** The operators of an FM synth and how they turn each other's phase. Sound runs from left to right:
    who modulates stands left of whom it modulates, and what is heard leads to the edge on the right.

    Drag from one operator to another to connect them, to itself for feedback, and to the edge to hear
    it. The dot on each line sets how much. A click chooses the operator that is edited. */
class AlgorithmDisplay final : public DeviceDisplay
{
public:
    explicit AlgorithmDisplay (ShownDevice&);

    std::function<void (int)> onChoose;
    int chosen() const                      { return shown; }
    void choose (int index);

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    /** Where an operator is drawn. */
    juce::Point<float> placeOf (int index) const        { return places[(std::size_t) index]; }
    static juce::Colour colorOf (int index);

private:
    static constexpr int numOperators = dsp::fm::numOperators;
    static constexpr float nodeSize = 22.0f, outputWidth = 26.0f, trayHeight = 26.0f;

    struct Line { int to = 0, by = 0; float amount = 0; };

    std::array<juce::Point<float>, (std::size_t) numOperators> places;
    std::array<bool, (std::size_t) numOperators> isOn {};
    std::vector<Line> lines;
    std::array<std::optional<float>, (std::size_t) numOperators> outputs;       // how high those that are heard reach the edge
    int shown = 0;

    struct Pulling { int from = 0; juce::Point<float> at; bool hasMoved = false; };
    std::optional<Pulling> pulling;

    static std::string idOf (int index, const char* name)       { return "op" + std::to_string (index + 1) + "." + name; }
    static std::string amountId (int to, int by);

    float outputEdge() const                { return (float) getWidth() - outputWidth; }
    std::optional<int> operatorAt (juce::Point<float>) const;
    juce::Point<float> pointOn (const Line&, float share) const;
    juce::Path pathOf (const Line&) const;
    juce::Path outputOf (int index) const;
    void placeOutputs (float height);
    void drawLine (juce::Graphics&, const Line&) const;
    void drawOperator (juce::Graphics&, int index) const;
    void connect (int by, int to);

    void valuesChanged() override;
    void resized() override                 { DeviceDisplay::resized(); valuesChanged(); }
    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};
}
