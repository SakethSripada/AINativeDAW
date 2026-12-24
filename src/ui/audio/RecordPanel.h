#pragma once

#include "ui/controls/Button.h"
#include "ui/controls/InputLevel.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Fills the editor of a track that records sound for as long as it has no clip to edit: what comes in, and one button. */
class RecordPanel final : public juce::Component, private Workspace::Listener, private FrameClock::Client
{
public:
    explicit RecordPanel (Workspace&);
    ~RecordPanel() override;

    /** The selected track if it records sound, else 0. */
    static int trackIn (const Workspace&);

    /** The program's own words about what comes in; empty if nothing needs saying. */
    juce::String advice() const;

    /** True if this microphone hears what these speakers play, because both are in the computer. */
    static bool hearsSpeakers (const juce::String& input, const juce::String& output);

    void setLevel (float gain);         // for pictures and tests, which have no microphone

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    Button record { "Record", Icon::record, "Record", Button::Face::solid };

private:
    static constexpr double patience = 3.0;             // seconds without a signal before it is mentioned

    Workspace& workspace;
    InputLevel level;
    double lastFrame = 0, quietFor = 0;
    juce::String said;

    juce::String inputName() const;
    juce::Rectangle<int> meterArea() const;
    void update();
    void recordingChanged() override                    { update(); }
    void sceneChanged (int parts) override              { if ((parts & Scene::tracks) != 0) repaint(); }
    void frame (double seconds) override;
};
}
