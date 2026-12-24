#pragma once

#include "dsp/devices/fm/FmParameters.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/SoundingNotes.h"

namespace daw::ui
{
/** The operators of an FM synth and how they turn each other's phase. Sound runs from left to right:
    who modulates stands left of whom it modulates, and what is heard leads to the edge on the right. An
    operator is as large as it is strong, has its envelope drawn in it, and glows while the envelope is open.

    Drag from one operator to another to connect them, to itself for feedback, and to the edge to hear
    it. The dot on each line sets how much, and the one on an operator's rim how strong it is. A click chooses
    the operator that is edited. */
class AlgorithmDisplay final : public DeviceDisplay
{
public:
    explicit AlgorithmDisplay (ShownDevice&);

    std::function<void (int)> onChoose;
    int chosen() const                      { return shown; }
    void choose (int index);

    /** The most notes that sound at once, where many connections allow fewer than are set; otherwise 0. */
    int noteLimit() const                   { return fewerNotes; }

    /** Room at the top for what stands over the drawing. */
    void setTop (float t)                   { if (std::exchange (top, t) != t) resized(); }

    void refresh() override;
    void resized() override                 { DeviceDisplay::resized(); valuesChanged(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    /** Where an operator is drawn, and how large. */
    juce::Point<float> placeOf (int index) const        { return places[(std::size_t) index]; }
    float sizeOf (int index) const                      { return sizes[(std::size_t) index]; }
    static juce::Colour colorOf (int index);

private:
    static constexpr int numOperators = dsp::fm::numOperators;
    static constexpr float outputWidth = 26.0f, trayHeight = 30.0f, traySize = 20.0f;

    struct Line { int to = 0, by = 0; float amount = 0; bool isBackward = false; };
    template <class Type> using ForEach = std::array<Type, (std::size_t) numOperators>;

    ForEach<juce::Point<float>> places;
    ForEach<float> sizes {}, open {};       // open: how far each envelope is, for the last note
    ForEach<bool> isOn {};
    std::vector<Line> lines;
    ForEach<std::optional<float>> outputs;  // how high those that are heard reach the edge
    int shown = 0, fewerNotes = 0;
    bool showsPitch = false;                // below each operator, if there is room
    float top = 0.0f, largest = 40.0f;      // the size of an operator at full level
    SoundingNotes notes { 4.0 };

    struct Pulling { int from = 0; juce::Point<float> at; bool hasMoved = false; };
    std::optional<Pulling> pulling;

    static std::string idOf (int index, const char* name)       { return "op" + std::to_string (index + 1) + "." + name; }
    static std::string amountId (int to, int by);

    float outputEdge() const                { return (float) getWidth() - outputWidth; }
    juce::Rectangle<float> boxOf (int index) const              { return juce::Rectangle<float> (sizeOf (index), sizeOf (index)).withCentre (placeOf (index)); }
    juce::Point<float> gripOf (int index) const;
    bool isGripAt (juce::Point<float>) const;
    std::optional<int> operatorAt (juce::Point<float>) const;
    juce::Point<float> pointOn (const Line&, float share) const;
    juce::Path pathOf (const Line&) const;
    juce::Path outputOf (int index) const;
    void markBackward();
    void placeOutputs (float bottom);
    void drawLine (juce::Graphics&, const Line&) const;
    void drawOperator (juce::Graphics&, int index) const;
    void connect (int by, int to);

    void valuesChanged() override;
    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
