#pragma once

#include "commands/PresetSound.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** A note that comes out of a note effect. Times are in beats. */
struct NoteOut { float start = 0, end = 0, pitch = 0, velocity = 0; };

/** What a copy of a note effect with the same settings and pattern makes of some notes within a number of beats. */
std::vector<NoteOut> playThrough (const ShownDevice&, const std::vector<commands::PlayedNote>&, double beats, double tempo);

/** What a note effect makes of a few notes. A copy of the device with the same settings plays them, so
    the picture is what one hears. The notes that go in are the pale ones behind. */
class NotesDisplay final : public DeviceDisplay
{
public:
    /** Times are in beats. */
    NotesDisplay (ShownDevice&, std::vector<commands::PlayedNote> example, double beats);

    void refresh() override;

private:
    const std::vector<commands::PlayedNote> example;
    const double beats;
    std::vector<NoteOut> result;
    juce::String context;                               // what the notes depend on besides the parameters

    double tempo() const;
    void valuesChanged() override;
    void draw (juce::Graphics&) override;
};
}
