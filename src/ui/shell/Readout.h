#pragma once

#include "ui/controls/ValueControl.h"
#include "ui/shell/TapTempo.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The panel in the transport with position, time, tempo, time signature and key. */
class Readout final : public juce::Component, public HintSource, public juce::SettableTooltipClient, private FrameClock::Client, private Workspace::Listener
{
public:
    explicit Readout (Workspace&);
    ~Readout() override;

    /** Tight is for small windows. The tap key beside the tempo sets it from clicks. Returns the width this takes. */
    int setFields (bool shouldBeTight, bool hasTap);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    /** The tempo: a number that can be dragged and typed. */
    class Tempo final : public ValueControl
    {
    public:
        Tempo();
        void paint (juce::Graphics&) override;
    protected:
        juce::Rectangle<int> editorBounds() const override      { return getLocalBounds().withHeight (24).translated (0, 3); }
        TextStyle editorStyle() const override                  { return TextStyle::display; }
    };

    enum Field { bar, time, tempoField, tap, meter, key, none };

    Workspace& workspace;
    Tempo tempo;
    TapTempo tapKey { workspace };
    std::optional<ProjectDrag> drag;
    juce::String barText, timeText;
    Field hovered = none;
    bool isTight = false;

    juce::Rectangle<int> areaOf (Field) const;
    Field fieldAt (int x) const;
    void showMeters();
    void showKeys();
    void frame (double) override;
    void sceneChanged (int parts) override;
};
}
