#pragma once

#include "ui/controls/ValueControl.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The panel in the transport with position, time, tempo, time signature and key. */
class Readout final : public juce::Component, public HintSource, public juce::SettableTooltipClient, private FrameClock::Client, private Workspace::Listener
{
public:
    static constexpr int idealWidth = 388, tightWidth = 328;       // the second for small windows

    explicit Readout (Workspace&);
    ~Readout() override;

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
        juce::Rectangle<int> editorBounds() const override      { return getLocalBounds().withHeight (22); }
        TextStyle editorStyle() const override                  { return TextStyle::display; }
    };

    enum Field { bar, time, tempoField, meter, key, none };

    Workspace& workspace;
    Tempo tempo;
    std::optional<ProjectDrag> drag;
    juce::String barText, timeText;
    Field hovered = none;

    juce::Rectangle<int> areaOf (Field) const;
    Field fieldAt (int x) const;
    void showMeters();
    void showKeys();
    void frame (double) override;
    void sceneChanged (int parts) override;
};
}
