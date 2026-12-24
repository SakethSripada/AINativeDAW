#pragma once

#include "ui/arrangement/ArrangementLayout.h"
#include "ui/support/Workspace.h"
#include "ui/support/timeline/Timeline.h"

namespace daw::ui
{
/** The named parts of the song, above the ruler. Dragging one takes its clips and automation
    along; dragging its left edge moves only the border. */
class SectionStrip final : public juce::Component, public HintSource
{
public:
    static constexpr int height = 20;

    SectionStrip (Workspace&, const ArrangementState&, Timeline&);

    std::function<void (TimeRange)> onSelect;
    std::function<void (std::optional<Ticks>)> onDropMoved;     // where a drag would put things

    /** Starts a section at the bar line before this and asks for its name. */
    void add (Ticks at);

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
    enum class Drag { none, move, copy, edge };

    Workspace& workspace;
    const ArrangementState& state;
    Timeline& timeline;
    int pressed = 0;                                            // the number of a section
    Drag drag = Drag::none;
    Ticks drop = 0;
    bool grabsEdge = false;

    juce::Rectangle<int> areaOf (const SectionItem&) const;
    const SectionItem* sectionAt (int x) const;
    bool isOnEdge (const SectionItem&, int x) const;
    Ticks dropFor (Ticks, bool isFree) const;
    void dragTo (const juce::MouseEvent&);
    void release (int clicks);
    void endDrag();
    void finish (Drag, int section, Ticks at);
    void rename (int section);
    void showMenu (const SectionItem&);
    void copy (int section, std::optional<Ticks> to);
};
}
