#pragma once

#include "ui/arrangement/ArrangementLayout.h"
#include "ui/controls/Button.h"
#include "ui/support/Workspace.h"
#include "ui/support/timeline/Timeline.h"

namespace daw::ui
{
/** The named parts of the song, above the ruler. Dragging one takes its clips and automation
    along; dragging its left edge moves only the border. The project follows at once. */
class SectionStrip final : public juce::Component, public HintSource
{
public:
    static constexpr int height = 22;

    SectionStrip (Workspace&, const ArrangementState&, Timeline&);

    std::function<void (TimeRange)> onSelect;
    std::function<void (TimeRange)> onReveal;                   // brings a new name into view

    /** Starts a section at the bar line before this and lets its name be typed. */
    void add (Ticks at);
    void rename (int section);

    /** Puts what lies on the strip where it belongs, after the view or the sections have changed. */
    void refresh();

    /** The one that was clicked last, while its bars are still what is selected. */
    const SectionItem* chosen() const;
    void deleteChosen();

    juce::Button& addButton()                       { return more; }
    juce::TextEditor* nameEditor()                  { return editor.get(); }

    void paint (juce::Graphics&) override;
    void resized() override                         { refresh(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override      { timeline.wheel (e, w); }
    void mouseMagnify (const juce::MouseEvent& e, float factor) override                            { timeline.magnify (e, factor); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    enum class Drag { none, move, copy, edge };

    Workspace& workspace;
    const ArrangementState& state;
    Timeline& timeline;
    Button more { "New section", Icon::plus, "Section" };
    std::unique_ptr<juce::TextEditor> editor;
    int edited = 0, hovered = 0, clicked = 0;                                // numbers of sections

    int pressed = 0;
    Drag drag = Drag::none;
    std::optional<ProjectDrag> change;
    std::vector<SectionItem> before;                            // when the drag began, which is where each step starts from
    Ticks grabbedAt = 0, drop = -1;
    bool grabsEdge = false;

    juce::Rectangle<int> areaOf (const SectionItem&) const;
    const SectionItem* sectionAt (int x) const;
    bool isOnEdge (const SectionItem&, int x) const;
    Ticks dropFor (Ticks, bool isFree) const;
    Ticks betweenNeighbors (Ticks) const;
    void dragTo (const juce::MouseEvent&);
    void apply (Ticks at);
    void endDrag (bool shouldKeep, int clicks);
    void finishRename (bool shouldKeep);
    void showMenu (const SectionItem&, Ticks at);
};
}
