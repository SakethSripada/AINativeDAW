#pragma once

#include "commands/Values.h"
#include "ui/controls/Knob.h"
#include "ui/support/Pane.h"
#include "ui/support/Waveforms.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Everything about one audio clip: its settings, and the whole file with the part it plays. */
class AudioView final : public juce::Component, private Workspace::Listener, private Selection::Listener
{
public:
    explicit AudioView (Workspace&);
    ~AudioView() override;

    /** The one selected clip if it is audio, else nullptr. */
    static const ClipItem* clipIn (const Workspace&);

    void paint (juce::Graphics&) override;
    void resized() override;

    // For tests.
    Knob& knob (juce::StringRef property);
    Button& toggle (juce::StringRef property);

private:
    struct Setting { const char* property; commands::Unit unit; Knob knob; juce::Rectangle<int> label, value; };

    Workspace& workspace;
    Waveforms waveforms;
    std::vector<std::unique_ptr<Setting>> settings;
    Button follow { "Follow the song's tempo", Icon::metronome, "Follow tempo", Button::Face::solid },
           loop { "Loop", Icon::loop, "Loop", Button::Face::solid },
           reverse { "Play backwards", Icon::none, "Reverse", Button::Face::solid },
           keepPitch { "Keep the pitch when the speed changes", Icon::none, "Keep pitch", Button::Face::solid },
           replace { "Use another file", Icon::folder, "Replace", Button::Face::solid };
    juce::Colour arcColour;                     // of the clip's track
    std::optional<ProjectDrag> change;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> title, wave;

    void add (const char* property, commands::Unit, juce::String name, juce::NormalisableRange<double>, double initial, bool startsInMiddle);
    void update();
    void chooseFile();
    void paintFile (juce::Graphics&, const ClipItem&);

    void sceneChanged (int parts) override          { if (parts & (Scene::clips | Scene::tracks | Scene::song)) update(); }
    void selectionChanged() override                { update(); }
};
}
