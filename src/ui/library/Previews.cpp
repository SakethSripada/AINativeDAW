#include "Previews.h"
#include "audio/FileAnalysis.h"
#include "devices/Catalog.h"
#include "library/PresetFacts.h"

namespace daw::ui
{
Previews::Previews (Workspace& w, SoundPlayer& p, MadePhrases& m, Settings& s) : workspace (w), player (p), phrases (m), settings (s)
{
    player.setGain ((float) settings.volume);
}

commands::PhraseFit Previews::fit() const
{
    // Reading all notes takes a moment, so it is done once for each change of the project. The tempo depends on where the song is.
    const int revision = workspace.session.revision();
    if (! known || known->first != revision) known.emplace (revision, commands::fitFor (workspace.session.project(), workspace.transport.position()));
    known->second.tempo = workspace.scene.tempoAt (workspace.transport.position());
    return known->second;
}

std::optional<MadePhrases::Wanted> Previews::wantedFor (const library::SoundEntry& entry) const
{
    auto preset = entry.canHear ? library::Catalog::get().presetOf (entry.id) : std::nullopt;
    if (! preset) return {};

    // An effect sounds the same whatever the key, and a drum has only a tempo.
    auto fitNow = fit();
    if (entry.kind == library::effectKind && ! presets::isForNotes (*preset)) fitNow = {};
    if (entry.kind == "drums") { fitNow.key.reset(); fitNow.root.reset(); }
    return MadePhrases::Wanted { entry.id, std::move (*preset), std::move (fitNow) };
}

void Previews::prepare (const std::vector<library::SoundEntry>& entries)
{
    std::vector<MadePhrases::Wanted> wanted;
    for (auto& e : entries)
        if (auto w = wantedFor (e); w && phrases.find (*w) == nullptr) wanted.push_back (std::move (*w));
    phrases.makeSoon (std::move (wanted));
}

SoundPlayer::Request Previews::requestFor (const presets::Preset& preset, const commands::PhraseFit& fit)
{
    SoundPlayer::Request request;
    request.maker = SoundPlayer::Request::Maker { commands::PresetSound::sampleRate, commands::auditionSeconds (preset, fit), [preset, fit] (const SoundPlayer::Request::Add& add)
    {
        return commands::auditionPreset (preset, [&] (auto left, auto right) { return add (left.data(), right.data(), (int) left.size()); }, fit);
    } };
    return request;
}

SoundPlayer::Request Previews::requestFor (const LibraryItem& item, double now) const
{
    SoundPlayer::Request request;
    const double tempo = workspace.scene.tempoAt (workspace.transport.position());

    if (item.kind == LibraryItem::Kind::catalog)
    {
        const auto wanted = wantedFor (item.entry);
        if (! wanted) return request;
        const double seconds = commands::auditionSeconds (wanted->preset, wanted->fit);

        request.maker = SoundPlayer::Request::Maker { commands::PresetSound::sampleRate, seconds, [wanted = *wanted, &made = phrases] (const SoundPlayer::Request::Add& add) -> Status
        {
            if (const auto known = made.load (wanted)) { add (known->left.data(), known->right.data(), (int) known->left.size()); return Ok {}; }

            // It is heard while it is made, and kept for the next time if it was made to the end.
            commands::StereoAudio whole;
            bool isWanted = true;
            const auto status = commands::auditionPreset (wanted.preset, [&] (auto left, auto right)
            {
                whole.left.insert (whole.left.end(), left.begin(), left.end());
                whole.right.insert (whole.right.end(), right.begin(), right.end());
                isWanted = add (left.data(), right.data(), (int) left.size());
                return isWanted;
            }, wanted.fit);
            if (status && ! whole.left.empty() && whole.left.size() >= (std::size_t) (commands::auditionSeconds (wanted.preset, wanted.fit) * commands::PresetSound::sampleRate) - commands::PresetSound::blockSize) made.keep (wanted, std::move (whole));
            return status;
        } };
    }
    else
    {
        request.file = item.file;
        request.part = item.part;
        if (! settings.isSynced) return request;
        if (item.facts.tempo) request.stretch = *item.facts.tempo / tempo;
        if (const auto key = MusicalKey::parse (workspace.scene.key()); key && item.facts.key) request.pitch = semitonesToFit (*item.facts.key, *key);
    }

    if (workspace.transport.isPlaying())
    {
        request.beatLength = 60000.0 / tempo;
        request.beatAt = now + (1.0 - notation::toBeats (workspace.transport.position() % notation::ticksPerBeat)) * request.beatLength;
    }

    return request;
}

bool Previews::play (const LibraryItem& item)
{
    const bool canHear = item.kind == LibraryItem::Kind::audio || (item.kind == LibraryItem::Kind::catalog && item.entry.canHear);
    if (! canHear) { stop(); return false; }
    player.play (requestFor (item, juce::Time::getMillisecondCounterHiRes()));

    // Whoever hears a loop may drag it next, and is shown then how long it gets.
    if (item.kind == LibraryItem::Kind::audio && settings.isSynced) audio::analyzeSoon (item.file);
    return true;
}

juce::String Previews::describe (const LibraryItem& item) const
{
    if (item.kind == LibraryItem::Kind::midi) return "Notes for several instruments";

    if (item.kind == LibraryItem::Kind::audio)
    {
        const bool isFitted = settings.isSynced && (item.facts.tempo || (item.facts.key && workspace.scene.key().isNotEmpty()));
        return isFitted ? "In the song's tempo and key" : "As it is";
    }

    if (! item.entry.canHear) return toJuce (item.entry.whyNot).substring (0, 1).toUpperCase() + toJuce (item.entry.whyNot).substring (1);
    if (item.entry.kind == "drums") return {};
    if (item.entry.kind == library::effectKind)
    {
        const auto* type = devices::findType (item.entry.id);
        return type != nullptr ? toJuce (type->description) : juce::String();
    }

    const auto now = fit();
    const auto like = now.likeWhat.isNotEmpty() ? " like your " + now.likeWhat.toLowerCase() : juce::String();
    if (now.key) return "An example, in " + now.key->name() + like;
    return now.root ? "An example, on " + pitchName (*now.root + 60).dropLastCharacters (1) + like : juce::String();
}
}
