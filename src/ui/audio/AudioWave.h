#pragma once

#include "ui/support/Waveforms.h"
#include "ui/support/Workspace.h"
#include "ui/support/timeline/Timeline.h"

namespace daw::ui
{
/** The file of an audio clip from end to end, with the part that the clip plays in color. It
    zooms and scrolls as the other timelines do, with time counted in the file. */
class AudioWave final : public juce::Component, public HintSource
{
public:
    explicit AudioWave (Workspace&);

    /** 48000 of them are a second. */
    static constexpr double ticksPerSecond = 48000.0;

    TimeAxis axis;
    Timeline timeline;

    void setClip (const ClipItem*);
    void frame (double seconds);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override                                             { timeline.press (timeline.makePanDrag (e), e); }
    void mouseDrag (const juce::MouseEvent& e) override                                             { timeline.drag (e); }
    void mouseUp (const juce::MouseEvent& e) override                                               { timeline.release (e); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override      { timeline.wheel (e, w); }
    void mouseMagnify (const juce::MouseEvent& e, float factor) override                            { timeline.magnify (e, factor); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    Workspace& workspace;
    Waveforms waveforms;
    double scrollY = 0.0, length = 0.0;         // the length of the file on the axis
    int shownClip = 0, playheadX = -1;

    const ClipItem* clip() const                { return workspace.scene.clip (shownClip); }
    std::optional<double> placeInFile() const;  // of the playhead, in ticks
    void updateLimits();
};
}
