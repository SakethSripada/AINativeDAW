#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/EnvelopeEditor.h"

namespace daw::ui
{
/** How the pitch of an 808 falls to the note. */
class PitchFall final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

private:
    static constexpr double longest = 1000.0;           // milliseconds across the drawing

    /** The start takes more room than the end, since that is where most of it happens. */
    float xOf (double ms) const             { return (float) getWidth() * (float) std::sqrt (ms / longest); }
    double timeAt (float x) const           { return longest * juce::square (juce::jlimit (0.0, 1.0, (double) x / getWidth())); }

    float highest() const                   { return juce::jmax (24.0f, value ("punch") + value ("drop")) * 1.1f; }
    float yOf (float semitones) const       { return (float) getHeight() - 14.0f - semitones / highest() * ((float) getHeight() - 24.0f); }
    float semitonesAt (double ms) const;

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class Bass808View final : public DeviceView
{
public:
    explicit Bass808View (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 860; }
    void refresh() override;
    void resized() override;

private:
    PitchFall pitch { device };
    EnvelopeEditor level { device, { {}, "attack", "hold", "decay", {}, "release", {}, {} } };
};
}
