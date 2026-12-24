#pragma once

#include "ui/arrangement/ArrangementLayout.h"
#include "ui/support/Workspace.h"
#include "ui/support/timeline/Timeline.h"

namespace daw::ui
{
/** The changes of tempo and meter, above the ruler. Dragging one sideways moves it, and dragging
    a tempo up or down changes it. The way between two tempos is drawn as a line where it glides. */
class SongTimeStrip final : public juce::Component, public HintSource
{
public:
    static constexpr int height = 20;

    SongTimeStrip (Workspace&, const ArrangementState&, Timeline&);

    /** Whether there is anything to show. */
    bool isNeeded() const;

    /** Ask for a new value from the bar or grid line before this on. */
    void addTempo (Ticks at);
    void addMeter (Ticks at);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override      { timeline.wheel (e, w); }
    void mouseMagnify (const juce::MouseEvent& e, float factor) override                            { timeline.magnify (e, factor); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    struct Mark { bool isMeter = false; std::size_t index = 0; Ticks at = 0; juce::String text; juce::Rectangle<int> area; };

    Workspace& workspace;
    const ArrangementState& state;
    Timeline& timeline;
    std::optional<Mark> pressed;
    std::vector<daw::songtime::TempoChange> dragged;            // the tempos as a drag would leave them
    Ticks meterDrop = 0, grabbedAt = 0;
    enum class Way { none, sideways, upright } way = Way::none;

    const std::vector<daw::songtime::TempoChange>& tempos() const;
    std::vector<Mark> marks() const;
    std::optional<Mark> markAt (juce::Point<int>) const;
    void dragTo (const juce::MouseEvent&);
    void release();
    void endDrag();
    juce::String position (Ticks) const;
    void askForTempo (Ticks at, double current);
    void askForMeter (int bar, const juce::String& current);
    void showMenu (const Mark&);
};
}
