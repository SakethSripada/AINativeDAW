#pragma once

#include "ui/browser/BrowserItem.h"
#include "ui/controls/ValueControl.h"
#include "ui/steps/StepLayout.h"
#include "ui/support/NoteDrag.h"
#include "ui/support/NoteEdits.h"
#include "ui/support/timeline/Timeline.h"

namespace daw::ui
{
/** The rows of the step sequencer: one for each track that the pattern plays, with its name
    and levels on the left. A track that plays a kit has one for each of its drums. */
class StepsCanvas final : public juce::Component, public HintSource, public DropReceiver, private Hints::Listener
{
public:
    static constexpr int headerWidth = 212;

    StepsCanvas (Workspace&, const ShownNotes&, StepLayout&, TimeAxis&, double& scrollY);
    ~StepsCanvas() override                 { workspace.hints.removeListener (this); }

    StepShape shape;                        // which the timeline measures by, so before it
    Timeline timeline;

    std::function<void (int track)> onRename;

    void rebuild();                         // after the pattern or the layout changed
    bool cancelDrag();
    int idealHeight() const;
    int rowHeight() const                   { return layout.rowHeight; }
    int scrollX() const                     { return juce::roundToInt (axis.origin / axis.ticksPerPixel); }

    /** Moves the view, the drag and the lit step on. */
    void frame (double seconds);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override      { timeline.wheel (e, w); }
    void mouseMagnify (const juce::MouseEvent& e, float factor) override                            { timeline.magnify (e, factor); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;
    std::optional<Drop> dropAt (juce::Point<int>, const BrowserItems&) override;

private:
    enum class Part { none, mute, name, pan, level, cell, add };
    enum class Edit { none, paint, erase, velocity, knob };

    struct Row
    {
        int track = 0;
        std::optional<int> pitch;               // of one drum of a kit
        juce::String name;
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
    const ShownNotes& shown;
    StepLayout& layout;
    TimeAxis& axis;
    double& scrollY;
    std::vector<Row> rows;

    Spot hovered, pressed;
    Edit edit = Edit::none;
    std::optional<NoteDrag> notes;
    std::optional<ProjectDrag> knob;
    notation::ChannelNotes edited;          // the lanes touched by this drag
    FineDrag knobDrag;
    ValueSpec levelSpec = ValueSpec::level ("Level"), panSpec = ValueSpec::pan ("Pan");
    int startVelocity = 100, playingStep = -1;
    bool hasSeveralColors = false;
    std::map<std::string, std::map<int, std::string>> kits;         // the names of their drums, by sound

    const PatternItem* pattern() const      { return shown.item(); }
    bool canAdd() const;
    Spot spotAt (juce::Point<int>) const;
    juce::Rectangle<int> boundsOf (int row) const       { return { 0, row * layout.rowHeight - juce::roundToInt (scrollY), getWidth(), layout.rowHeight }; }
    juce::Rectangle<int> cellAt (int row, int step) const;
    juce::Rectangle<int> columnAt (int step) const;
    int pitchFor (const Row&) const;
    const std::map<int, std::string>& drumsOf (int track);          // empty if it plays no kit
    void addRows (const PatternItem&, int track);

    void paintHeader (juce::Graphics&, int row);
    void paintCells (juce::Graphics&, int row, juce::Rectangle<int> visible);
    void paintMelody (juce::Graphics&, int row);
    void paintMarks (juce::Graphics&, int row);
    void applyTo (const Spot&);
    void hintChanged() override             { repaint(); }
    void dragTo (const juce::MouseEvent&);
    void endDrag();
    void showMenu (int row);
    void setRow (const Row&, const juce::String& label, NoteList);
};
}
