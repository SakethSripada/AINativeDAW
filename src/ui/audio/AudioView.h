#pragma once

#include "commands/Values.h"
#include "ui/audio/AudioHeader.h"
#include "ui/audio/AudioRuler.h"
#include "ui/controls/Choice.h"
#include "ui/controls/Knob.h"
#include "ui/controls/ToolRow.h"
#include "ui/support/FileDialog.h"
#include "ui/support/Pane.h"

namespace daw::ui
{
/** Everything about one audio clip: what its file is, how it goes with the song, its settings, and the whole
    file along the bars with the part it plays. */
class AudioView final : public juce::Component, private Workspace::Listener, private Selection::Listener
{
    AudioState state;

public:
    explicit AudioView (Workspace&);
    ~AudioView() override;

    /** What the editors show if it is audio, else nullptr. */
    static const ClipItem* clipIn (const Workspace& w)      { return AudioState::selectedClip (w); }

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    /** Zooming and the grid. The pane that it is shown in passes these on. */
    bool canPerform (Action) const;
    void performAction (Action);
    bool stepBack()                     { return wave.cancelDrag(); }

    AudioCanvas wave;

    // For tests.
    AudioState& viewState()             { return state; }
    AudioHeader& fileHeader()           { return header; }
    AudioRuler& timeRuler()             { return ruler; }
    Knob& knob (juce::StringRef property);
    Button& toggle (juce::StringRef property);
    Button& matchButton()               { return fit; }
    Button& leadButton()                { return lead; }
    Button& chopButton()                { return chop; }
    Button& normalizeButton()           { return normalize; }
    Dropdown& stretchChoice()           { return stretch; }

private:
    struct Setting { const char* property; commands::Unit unit; Knob knob; juce::Rectangle<int> label, value; };

    Workspace& workspace;
    AudioHeader header;
    AudioRuler ruler;
    std::vector<std::unique_ptr<Setting>> settings;
    Segmented tools { "Tool", { { Icon::pointer, {}, "Pointer", shortcutText (Action::pointerTool) }, { Icon::scissors, {}, "Cut", shortcutText (Action::sliceTool) } } };
    Dropdown grid { "Grid" }, stretch { "Stretching" };
    Button follow { "Follow the song's tempo", Icon::metronome, "Follow the song's tempo", Button::Face::solid },
           lead { "Song follows this", Icon::none, "Song follows this", Button::Face::solid },
           fit { "Fit to the song", Icon::magnet, "Fit to the song", Button::Face::solid },
           chop { "Cut into pads", Icon::scissors, "Cut into pads", Button::Face::solid },
           mix { "Mix with other songs", Icon::none, "Mix songs...", Button::Face::solid },
           loop { "Loop", Icon::loop, "Loop", Button::Face::solid },
           reverse { "Reverse", Icon::none, "Reverse", Button::Face::solid },
           normalize { "Normalize", Icon::none, "Normalize", Button::Face::solid },
           keepPitch { "Keep the pitch when the speed changes", Icon::none, "Keep pitch", Button::Face::solid };
    juce::Colour arcColor;                      // of the clip's track
    std::optional<ProjectDrag> change;
    FileDialog fileDialog;
    ToolRow toolRow;
    juce::Rectangle<int> stretchLabel;

    void add (const char* property, commands::Unit, juce::String name, juce::NormalisableRange<double>, double initial, bool startsInMiddle);
    void connectButtons();
    void runOnClip (const char* label, const char* command, const char* arguments = "");
    void update();
    void updateStretch();
    void chooseFile();
    void setGrid (Ticks);

    void sceneChanged (int parts) override          { if (parts & (Scene::clips | Scene::tracks | Scene::song)) update(); }
    void selectionChanged() override                { update(); }
    void toolChanged() override                     { tools.setSelected (workspace.tool() == Tool::slice ? 1 : 0); }
};
}
