#include "PhraseFit.h"
#include "commands/TrackSound.h"
#include "library/PresetFacts.h"
#include "library/SoundKinds.h"
#include "model/Patterns.h"
#include "model/SongTime.h"
#include <set>

namespace daw::commands
{
namespace
{
constexpr double writtenTempo = 120;                    // of the phrases, which are kept in seconds

using Amounts = std::array<double, 12>;

/** Moves notes to the nearest allowed one; of two that are as near, the one below. */
float nearest (float pitch, const std::function<bool (int)>& isAllowed)
{
    const int written = juce::roundToInt (pitch);
    for (int away = 0; away < 12; ++away)
        for (int candidate : { written - away, written + away })
            if (isAllowed (candidate)) return (float) candidate;
    return pitch;
}
}

std::string PhraseFit::toText() const
{
    return (key ? key->toText().toStdString() : root ? std::to_string (*root) : std::string()) + " " + std::to_string (juce::roundToInt (tempo * 100));
}

PhraseFit fitFor (const Project& project, notation::Ticks at)
{
    PhraseFit fit;
    fit.tempo = songtime::tempoAt (project.edit(), at);
    fit.key = MusicalKey::parse (project.edit().state.getChildWithName (ids::project)["key"].toString());
    if (fit.key) return fit;

    // What is written so far, by how long each note sounds.
    struct Voice { Amounts amounts {}; double pitches = 0, total = 0; };
    std::map<int, Voice> voices;
    std::optional<int> lowest;

    // Patterns that no clip plays any more say nothing about the song.
    std::set<int> played;
    for (auto& p : patterns::placements (project)) played.insert (Project::numberOf (p.pattern));

    for (auto& pattern : patterns::all (project))
    {
        if (! played.contains (Project::numberOf (pattern))) continue;
        for (auto& [number, notes] : patterns::notesIn (project, pattern))
        {
            const auto* track = project.track (number);
            if (track == nullptr || kindOf (project, *track) != TrackKind::melodic) continue;
            for (auto& note : notes)
            {
                if (note.mute) continue;
                auto& voice = voices[number];
                const auto length = (double) note.length;
                voice.amounts[(std::size_t) (note.pitch % 12)] += length;
                voice.pitches += length * note.pitch;
                voice.total += length;
                lowest = std::min (note.pitch, lowest.value_or (note.pitch));
            }
        }
    }

    if (! lowest) return fit;
    Amounts all {};
    const Voice* deepest = nullptr;
    int deepestTrack = 0;

    for (auto& [number, voice] : voices)
    {
        for (std::size_t i = 0; i < all.size(); ++i) all[i] += voice.amounts[i];
        if (deepest == nullptr || voice.pitches / voice.total < deepest->pitches / deepest->total) { deepest = &voice; deepestTrack = number; }
    }

    fit.key = bestKey (all);
    if (! fit.key) fit.root = *lowest % 12;
    fit.likeWhat = project.track (deepestTrack)->getName();
    return fit;
}

Phrase phraseFor (const presets::Preset& preset, const PhraseFit& fit)
{
    auto phrase = phraseFor (preset);
    const double stretch = writtenTempo / juce::jlimit (20.0, 400.0, fit.tempo);
    phrase.seconds *= stretch;
    for (auto& n : phrase.notes) { n.start *= stretch; n.length *= stretch; }

    const bool isTonal = (presets::playsNotes (preset) || presets::isForNotes (preset)) && library::placeOf (preset).kind != "drums";
    if (! isTonal || (! fit.key && ! fit.root)) return phrase;

    if (fit.key)
    {
        // The whole phrase moves into the key as the shortest way goes, and what still stands out goes to the nearest note.
        Amounts amounts {};
        for (auto& n : phrase.notes) amounts[(std::size_t) (juce::roundToInt (n.pitch) % 12)] += n.length;
        const auto written = bestKey (amounts);
        const int shift = written ? semitonesToFit (*written, *fit.key) : 0;
        for (auto& n : phrase.notes) n.pitch = nearest (n.pitch + (float) shift, [&] (int p) { return p >= 0 && fit.key->contains (p); });
    }
    else
    {
        for (auto& n : phrase.notes) n.pitch = nearest (n.pitch, [&] (int p) { return p >= 0 && (p % 12 == *fit.root || p % 12 == (*fit.root + 7) % 12); });

        // Notes of a chord that meet on one pitch are one note.
        std::vector<PlayedNote> kept;
        for (auto& n : phrase.notes)
            if (std::ranges::none_of (kept, [&] (auto& k) { return k.start == n.start && k.pitch == n.pitch; })) kept.push_back (n);
        phrase.notes = std::move (kept);
    }

    return phrase;
}

std::string textOf (const Phrase& phrase, const PhraseFit& fit, notation::Ticks bar)
{
    std::vector<notation::Note> notes;
    const auto ticks = [&] (double seconds) { return notation::fromBeats (std::round (seconds * fit.tempo / 60.0 * 16.0) / 16.0); };

    for (auto& n : phrase.notes)
    {
        notation::Note note;
        note.start = ticks (n.start);
        note.length = std::max<notation::Ticks> (notation::ticksPerBeat / 16, ticks (n.length));
        note.pitch = juce::roundToInt (n.pitch);
        note.velocity = juce::jlimit (1, 127, juce::roundToInt (n.velocity * 127.0f));
        notes.push_back (note);
    }

    notation::NotesContext context;
    context.ticksPerBar = bar;
    return notation::printNotes ({ { 0, std::move (notes) } }, context);
}
}
