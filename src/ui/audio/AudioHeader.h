#pragma once

#include "ui/audio/AudioState.h"
#include "ui/controls/ValueControl.h"

namespace daw::ui
{
/** The file of an audio clip in one line: its name, its tempo and how to count it, its key, and how long the
    part is that plays. */
class AudioHeader final : public juce::Component
{
public:
    explicit AudioHeader (AudioState&);

    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

    bool isChanging() const             { return change.has_value(); }
    void cancelChange()                 { change.reset(); }

    std::function<void()> onReplace;

    // For tests.
    ValueControl& tempoField()          { return tempo; }
    Button& halfButton()                { return half; }
    Button& doubleButton()              { return twice; }
    const juce::String& keyText() const     { return key; }
    const juce::String& lengthText() const  { return length; }

private:
    /** A number that can be dragged and typed. */
    class Tempo final : public ValueControl
    {
    public:
        Tempo();
        void paint (juce::Graphics&) override;
    };

    AudioState& state;
    Tempo tempo;
    Button half { "Count half as fast", Icon::none, "Half", Button::Face::solid }, twice { "Count twice as fast", Icon::none, "Double", Button::Face::solid },
           replace { "Use another file", Icon::folder, "Replace", Button::Face::solid };
    std::optional<ProjectDrag> change;
    juce::String name, key, length;
    juce::Rectangle<int> nameArea, keyArea, lengthArea;

    void recount (const char* by);
};
}
