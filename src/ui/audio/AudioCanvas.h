#pragma once

#include "ui/audio/AudioState.h"
#include "ui/support/Waveforms.h"
#include "ui/support/timeline/Timeline.h"

namespace daw::ui
{
/** The file of an audio clip along the bars of the song, with the part that the clip plays in color. Above it
    are the attacks that were found and the pins that hold places in the file on beats. */
class AudioCanvas final : public juce::Component, public HintSource
{
public:
    explicit AudioCanvas (AudioState&);

    AudioState& state;
    Timeline timeline;
    std::function<void()> onMoved;                              // the view, for the ruler
    std::function<void()> onAnalyzed;                           // the attacks, tempo and key are known now
    std::function<void (juce::PopupMenu&)> extendMenu;          // adds what can be done with the whole clip

    static constexpr int stripHeight = 20;

    /** What the pointer can take hold of. */
    enum class Zone { none, pin, attack, start, end, fadeIn, fadeOut, fadeInCurve, fadeOutCurve, gain, wave, strip };
    struct Hit { Zone zone = Zone::none; double seconds = 0; };     // of the pin or attack
    Hit hitTest (juce::Point<int>) const;

    /** Reads the clip anew. Another one is shown whole. */
    void clipChanged();
    void showWhole();
    void zoomToPart();
    bool cancelDrag();

    /** Moves the view and the playhead on. */
    void frame (double seconds);
    std::function<void (int x)> onPlayhead;                     // -1 when the clip isn't playing

    /** Pixels of the handles, for drawing and for the hands. */
    juce::Rectangle<int> waveArea() const           { return getLocalBounds().withTrimmedTop (stripHeight); }
    int yOfGain (double decibels) const;
    double fadePlace (bool isOut) const;

    /** Where the clip begins or ends. The start of a loop can be elsewhere. */
    double silentPlace (bool isOut) const;                        // where the fade ends or begins, on the axis
    juce::Point<float> curveHandle (bool isOut) const;
    bool showsFadeOut() const                       { return ! state.reading.loops; }       // its end can be in a later round

    AudioState::Keep keep = AudioState::Keep::song;             // while something is dragged

    bool keyPressed (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent& e) override                                         { timeline.drag (e); }
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override                                           { setHovered ({}); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override  { timeline.wheel (e, w); }
    void mouseMagnify (const juce::MouseEvent& e, float factor) override                        { timeline.magnify (e, factor); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    Waveforms waveforms;
    Hit hovered;
    int playheadX = -1;
    bool needsFit = true;

    Workspace& workspace() const                    { return state.workspace; }
    void addPin (double seconds);
    std::unique_ptr<CanvasDrag> beginDrag (const juce::MouseEvent&);
    void showMenu (const juce::MouseEvent&, const Hit&);
    void addCurves (juce::PopupMenu&, bool isOut);
    void setHovered (const Hit&);
    void updateLimits();
    void fitTo (double from, double to, bool isGlide);
    std::optional<double> placeOfPlayhead() const;
    Ref ref() const                                 { return { Kind::clip, state.clip }; }

    void paintGrid (juce::Graphics&, juce::Rectangle<int> visible) const;
    void paintWave (juce::Graphics&, const Waveform&, juce::Rectangle<int> visible, juce::Colour) const;
    void paintFades (juce::Graphics&) const;
    void paintEdges (juce::Graphics&, juce::Colour) const;
    void paintStrip (juce::Graphics&, juce::Rectangle<int> visible) const;
};
}
