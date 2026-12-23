#pragma once

#include "ui/browser/BrowserItem.h"
#include "ui/controls/ValueControl.h"
#include "ui/steps/StepLayout.h"
#include "ui/support/NoteDrag.h"
#include "ui/support/NoteEdits.h"

namespace daw::ui
{
/** The rows of the step sequencer: one for each track that the pattern plays, with its name
    and levels on the left. */
class StepsCanvas final : public juce::Component, public HintSource, public DropReceiver, public FrameClock::Client
{
public:
    static constexpr int headerWidth = 212;

    StepsCanvas (Workspace&, StepLayout&, int& scrollX);
    ~StepsCanvas() override;

    std::function<void (int track)> onRename;

    void rebuild();                         // after the pattern or the layout changed
    bool cancelDrag();
    int idealHeight() const;

    void paint (juce::Graphics&) override;
    void frame (double) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;
    std::optional<Drop> dropAt (juce::Point<int>, const BrowserItems&) override;

private:
    enum class Part { none, mute, name, pan, level, cell, add };
    enum class Edit { none, paint, erase, velocity, knob };

    struct Row
    {
        int track = 0;
        bool isMelodic = false;
        std::vector<StepCell> cells;
    };

    struct Spot
    {
        int row = -1;
        Part part = Part::none;
        int step = -1;
        bool operator== (const Spot&) const = default;
    };

    Workspace& workspace;
    StepLayout& layout;
    int& scrollX;
    std::vector<Row> rows;

    Spot hovered, pressed;
    Edit edit = Edit::none;
    std::optional<NoteDrag> notes;
    std::optional<ProjectDrag> knob;
    notation::ChannelNotes edited;          // the lanes touched by this drag
    FineDrag knobDrag;
    ValueSpec levelSpec = ValueSpec::level ("Level"), panSpec = ValueSpec::pan ("Pan");
    int startVelocity = 100, playingStep = -1;
    bool hasSeveralColours = false;

    const PatternItem* pattern() const      { return workspace.scene.pattern (workspace.selection.pattern()); }
    bool canAdd() const;
    Spot spotAt (juce::Point<int>) const;
    juce::Rectangle<int> boundsOf (int row) const       { return { 0, row * StepLayout::rowHeight, getWidth(), StepLayout::rowHeight }; }
    juce::Rectangle<int> cellAt (int row, int step) const;
    juce::Rectangle<int> columnAt (int step) const;
    int pitchFor (int track) const;

    void paintHeader (juce::Graphics&, int row);
    void paintCells (juce::Graphics&, int row, juce::Rectangle<int> visible);
    void paintMelody (juce::Graphics&, int row);
    void paintMarks (juce::Graphics&, int row);
    void applyTo (const Spot&);
    void showMenu (int row);
    void setLane (int track, const juce::String& label, NoteList);
};
}
