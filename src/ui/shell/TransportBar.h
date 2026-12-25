#pragma once

#include "ui/controls/Choice.h"
#include "ui/controls/Knob.h"
#include "ui/shell/Readout.h"
#include "ui/support/Actions.h"

namespace daw::ui
{
/** The strip at the top. At the left is what one sees, the library and the views, and what is done to the song as a
    whole. In the middle is playing: the keys, the position, and what helps to record. At the right is what goes out,
    and the panels of that side. */
class TransportBar final : public juce::Component, private Workspace::Listener, private commands::Session::Listener, private FrameClock::Client
{
public:
    TransportBar (Workspace&, std::function<void (Action)> perform, std::function<juce::PopupMenu()> pluginsMenu);
    ~TransportBar() override;

    /** Those in front have their buttons lit. */
    void setOpenViews (const std::vector<View>&);

    /** Mint while a proposal waits for the user. */
    void setReviewState (bool isOpen, int numWaiting);

    /** Shown in the button for exporting. Nothing when no export is running. */
    void setExportProgress (std::optional<float>);

    /** Of the button that plays. */
    juce::Rectangle<int> playArea() const                       { return play.getBounds(); }

    void setTyping (bool isOn)                                  { typing.setToggleState (isOn, juce::dontSendNotification); }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    /** Two bars with the level of the output, and the highest peak. */
    class MasterMeter final : public juce::Component, public HintSource, public FrameClock::Client
    {
    public:
        explicit MasterMeter (Workspace&);
        ~MasterMeter() override;
        void paint (juce::Graphics&) override;
        void frame (double) override;
        void mouseDown (const juce::MouseEvent&) override       { workspace.levels.clearHighest (masterChannel); }
        Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    private:
        Workspace& workspace;
        std::array<int, 4> drawn {};
        juce::String text { decibelText (-100.0f) };

        static constexpr int textWidth = 40;
        juce::Rectangle<int> bars() const                       { return getLocalBounds().withTrimmedLeft (10).withTrimmedRight (textWidth + 2); }
    };

    Workspace& workspace;
    std::function<void (Action)> perform;

    Button browser { "Library", Icon::panelLeft, {}, Button::Face::lamp }, toStart { "Return to start", Icon::skipBack }, play { "Play", Icon::play },
           record { "Record", Icon::record }, loop { "Loop", Icon::loop, {}, Button::Face::lamp }, metronome { "Metronome", Icon::metronome, {}, Button::Face::lamp },
           metronomeMenu { "Metronome and recording", Icon::chevronDown }, typing { "Typing keyboard", Icon::keyboard, {}, Button::Face::lamp },
           save { "Save", Icon::save }, undo { "Undo", Icon::undo }, redo { "Redo", Icon::redo },
           exportButton { "Export", Icon::none, "Export", Button::Face::solid }, plugins { "Plugins", Icon::plug, "Plugins", Button::Face::solid },
           history { "History", Icon::history, {}, Button::Face::lamp }, review { "Proposals", Icon::panelRight, {}, Button::Face::lamp };
    std::array<Button, 5> views;                        // in the order of the row
    Readout readout;
    Dropdown loopChoice { "What to loop" };
    std::optional<Transport::Range> namedBars;          // as the choice of bars is called now
    MasterMeter meter;
    Knob master;
    std::optional<ProjectDrag> masterDrag;
    juce::Rectangle<int> capsule, viewGroup;            // the one body of the keys for playback, and that of the library and the views

    void update();
    void updateLoop();
    void chooseLoop (int id);
    void showMetronomeMenu();
    void sceneChanged (int parts) override;
    void projectChanged (const commands::Step&) override        { update(); }
    void frame (double) override;
};
}
