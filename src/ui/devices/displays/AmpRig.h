#pragma once

#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/OwnFile.h"

namespace daw::ui
{
/** The chosen cabinet from the front, with as many speakers as it has, and before it the microphone, which is moved
    sideways from the middle of a cone to its edge and down away from the cloth. The cones light up with what they
    play. A recording of a cabinet can be dropped on it. */
class AmpRig final : public DeviceDisplay, public juce::FileDragAndDropTarget
{
public:
    explicit AmpRig (ShownDevice& d) : DeviceDisplay (d)    { keepLayers (0.05f); }

    void refresh() override;
    void paintOverChildren (juce::Graphics&) override;

    OwnFile& ownFile()                                      { return file; }
    void setHasLabels (bool l)                              { if (std::exchange (hasLabels, l) != l) resized(); }

    bool isInterestedInFileDrag (const juce::StringArray& files) override   { return OwnFile::canRead (files); }
    void fileDragEnter (const juce::StringArray&, int, int) override        { isDropTarget = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override                   { isDropTarget = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    OwnFile file { device, "Choose the response of a cabinet", "cabinets" };
    bool isDropTarget = false, hasLabels = true;
    float loudness = 0.0f;                                  // of what comes out, from 0 to 1

    /** Where the speakers are, in the order that they are drawn. The microphone stands before the first. */
    struct Cabinet { juce::Rectangle<float> box; std::vector<juce::Point<float>> cones; float radius = 0.0f; };
    Cabinet cabinet() const;
    bool hasCabinet() const                                 { return ! file.isUsed() && device.choice ("cabinet") > 0; }
    float farthest() const                                  { return (float) getHeight() * 0.36f; }
    juce::Point<float> microphone (const Cabinet&) const;

    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};

/** The tubes of the chosen amplifier, as many as its sound goes through. They glow with how hard they work. */
class AmpTubes final : public DeviceDisplay
{
public:
    explicit AmpTubes (ShownDevice& d) : DeviceDisplay (d)  { keepLayers (0.05f); }

    void refresh() override;
    double heat() const                                     { return glow; }

private:
    float glow = 0.0f;

    int count() const;
    juce::Rectangle<float> tube (int index) const;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};

/** What the tone controls and the speaker do to each frequency: the amplifier alone as a thin line, and filled what
    the microphone hears. */
class AmpTone final : public DeviceDisplay
{
public:
    explicit AmpTone (ShownDevice& d) : DeviceDisplay (d)   { keepLayers (0.12f); }

    /** A cabinet file has a tone that isn't known here. */
    void setHasFile (bool f)                                { if (std::exchange (hasFile, f) != f) renewShape(); }

private:
    static constexpr float highest = 24.0f, lowest = -36.0f;
    bool hasFile = false;

    float yOf (double db) const                             { return (float) ((highest - juce::jlimit ((double) lowest * 1.1, (double) highest, db)) / (highest - lowest)) * (float) getHeight(); }
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override                    {}
};
}
