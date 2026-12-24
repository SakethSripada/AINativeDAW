#include "SongCommands.h"
#include "commands/Properties.h"

namespace daw::commands
{
void addSongCommands (Registry& r)
{
    r.add (numberProperty (Kind::song, "tempo", "Speed at the start of the song", { te::TempoSetting::minBPM, te::TempoSetting::maxBPM, Unit::beatsPerMinute },
        [] (const Project& p, Ref)                  { return p.edit().tempoSequence.getTempo (0)->getBpm(); },
        [] (Transaction& t, Ref, double value)      { t.project.edit().tempoSequence.getTempo (0)->setBpm (value); }));

    r.add (textProperty (Kind::song, "meter", "Time signature at the start of the song, e.g. 4/4",
        [] (const Project& p, Ref) { return p.edit().tempoSequence.getTimeSig (0)->getStringTimeSig().toStdString(); },
        [] (Transaction& t, Ref, const std::string& text) -> Status
        {
            const auto parts = juce::StringArray::fromTokens (juce::String (text), "/", "");
            const int top = parts[0].getIntValue(), bottom = parts[1].getIntValue();

            if (parts.size() != 2 || top < 1 || top > 32 || ! (bottom == 2 || bottom == 4 || bottom == 8 || bottom == 16))
                return Error { "'" + text + "' is not a time signature; write 4/4 or 6/8" };

            t.project.edit().tempoSequence.getTimeSig (0)->setStringTimeSig (juce::String (text));
            return Ok {};
        }));

    r.add (textProperty (Kind::song, "key", "Key of the song, e.g. F#m or D dorian. Marks the note grid; chords and note effects can follow it",
        [] (const Project& p, Ref) { return p.edit().state.getChildWithName (ids::project)["key"].toString().toStdString(); },
        [] (Transaction& t, Ref, const std::string& text) -> Status
        {
            t.project.edit().state.getChildWithName (ids::project).setProperty ("key", juce::String (text), &t.project.undo());
            return Ok {};
        }));
}
}
