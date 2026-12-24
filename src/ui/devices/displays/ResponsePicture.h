#pragma once

#include "dsp/impulse/ImpulseShaper.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/LevelTrail.h"
#include "ui/devices/displays/OwnFile.h"

namespace daw::ui
{
/** What comes back for a click, with the left ear above the middle and the right ear below, in decibels over time. It
    is the response that is heard, after everything that shapes it, and is shaped by its edges: its end is trimmed,
    its lower corner stretches it, its start is faded in and moved away from the dry sound, and its tail is raised.
    While something plays, each sound runs through it as light, as the reverb is just then ringing with it. An
    audio file can be dropped on it to take the place of the built-in space. */
class ResponsePicture final : public DeviceDisplay, public juce::FileDragAndDropTarget
{
public:
    explicit ResponsePicture (ShownDevice&);

    void refresh() override;
    void paintOverChildren (juce::Graphics&) override;

    OwnFile& ownFile()                                      { return file; }
    /** In the chain there is no room for all words. */
    void setHasLabels (bool l)                              { if (std::exchange (hasLabels, l) != l) resized(); }
    /** True while the sound that came in still runs through it. */
    bool isLit() const                                      { return lit; }

    bool isInterestedInFileDrag (const juce::StringArray& files) override   { return OwnFile::canRead (files); }
    void fileDragEnter (const juce::StringArray&, int, int) override        { isDropTarget = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override                   { isDropTarget = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    static constexpr float quietest = -72.0f;
    static constexpr int barStep = 3;                       // pixels from one bar to the next

    std::shared_ptr<const dsp::ImpulseOutline> outline;
    OwnFile file { device, "Choose the response of a space", "spaces" };
    bool isDropTarget = false, hasLabels = true, lit = false;
    double tempo = 120.0, shownSpan = 1.0, audibleSeconds = 1.0;

    LevelTrail heard;                                       // how bright each moment is, from 0 to 1
    double lastSound = -100.0;                              // seconds, when something was heard

    double predelay() const;                                // seconds
    double whole() const                                    { return outline != nullptr ? juce::jmax (0.01, outline->wholeSeconds) : 1.0; }
    double wantedSpan() const;                              // seconds across the drawing
    float xOf (double seconds) const                        { return (float) (seconds / shownSpan * getWidth()); }
    double secondsAt (float x) const                        { return (double) x / getWidth() * shownSpan; }
    float bottom() const                                    { return (float) getHeight() - 16.0f; }
    float middle() const                                    { return bottom() * 0.5f; }
    float reach() const                                     { return middle() - 8.0f; }
    /** The highest level of an ear within some pixels, from 0 to 1. */
    float heightAt (std::size_t ear, float fromX, float toX) const;
    /** Seconds until the end of the whole response has fallen below what the picture shows. */
    double audible() const                                  { return audibleSeconds; }
    double measureAudible() const;
    bool listen();

    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
