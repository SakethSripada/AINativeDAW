#pragma once

#include "ui/audio/AudioCanvas.h"

namespace daw::ui
{
/** The bars of the song above the file of a clip, which can begin before the first of them. A click or a drag
    moves the playhead. */
class AudioRuler final : public juce::Component, public HintSource
{
public:
    explicit AudioRuler (AudioCanvas&);

    void setPlayhead (int x);                                   // -1 to hide it

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent& e) override                                         { canvas.timeline.drag (e); }
    void mouseUp (const juce::MouseEvent& e) override                                           { canvas.timeline.release (e); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override  { canvas.timeline.wheel (e, w); }
    void mouseMagnify (const juce::MouseEvent& e, float factor) override                        { canvas.timeline.magnify (e, factor); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    AudioCanvas& canvas;
    int playheadX = -1;

    void locate (const juce::MouseEvent&);
};
}
