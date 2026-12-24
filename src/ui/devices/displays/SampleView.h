#pragma once

#include "DeviceDisplay.h"
#include "SampleOutline.h"
#include "ui/controls/Button.h"
#include "ui/support/FileDialog.h"
#include "devices/SampleLoader.h"

namespace daw::ui
{
/** The sample of an instrument, with the place that is playing. Files can be dropped on it. */
class SampleView : public DeviceDisplay, public juce::FileDragAndDropTarget
{
public:
    explicit SampleView (ShownDevice& d) : DeviceDisplay (d) {}

    void refresh() override;
    void paintOverChildren (juce::Graphics&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override    { isDropTarget = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override               { isDropTarget = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

    /** Asks for a file to play. */
    void chooseFile();

    juce::String fileName() const;
    /** How long it is and how it was recorded; empty without one. */
    juce::String facts() const;

protected:
    devices::SamplePtr sample;              // null while there is none

    /** Draws the sample each time. One that keeps it as its shape draws only the words for when there is none. */
    void draw (juce::Graphics&) override;
    void drawWords (juce::Graphics&) const;
    const SampleOutline& outline() const                    { return waveform; }
    virtual void drawSample (juce::Graphics&, const SampleOutline&) = 0;
    virtual void sampleChanged()                            {}
    void press (const juce::MouseEvent& e) override       { if (sample == nullptr && e.getNumberOfClicks() == 1) chooseFile(); }

    /** Positions in the sample are in percent of its length. */
    float xOf (double percent) const                        { return (float) (percent * 0.01 * getWidth()); }
    double percentAt (float x) const                        { return juce::jlimit (0.0, 100.0, 100.0 * x / getWidth()); }
    Axis positionAxis (std::string id) const                { return { std::move (id), [this] (float x) { return percentAt (x); } }; }

private:
    SampleOutline waveform;
    devices::SampleLoader::State state = devices::SampleLoader::State::empty;
    juce::String problem;
    float playhead = 0.0f;
    bool isDropTarget = false;
    FileDialog fileDialog;
};

/** The name of the sample, and buttons to load another one or to take it out. */
class SampleBar final : public juce::Component
{
public:
    SampleBar (ShownDevice&, SampleView&);

    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    ShownDevice& device;
    SampleView& view;
    juce::String shown, facts;
    Button load { "Load sample", Icon::folder, "Load" }, clear { "Remove sample", Icon::cross };
};
}
