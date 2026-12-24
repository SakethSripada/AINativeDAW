#include "PresetAudition.h"
#include "library/PresetFacts.h"
#include "library/PresetWords.h"

namespace daw::commands
{
namespace
{
constexpr double effectSeconds = 4;

StereoAudio played (const char* text, const Phrase& phrase)
{
    const auto preset = presets::parse ("Audition", text);
    auto sound = preset ? PresetSound::create (*preset) : Result<PresetSound> (preset.error());
    jassert (sound);
    return sound ? sound->play (phrase) : StereoAudio();
}

/** Singers are rarely quite in tune, and only then there is something to hear when they are tuned. */
const StereoAudio& voice()
{
    static const auto audio = sing ({ { { 0, 0.4, 60.32f }, { 0.5, 0.4, 62.73f, 0.5f }, { 1, 0.7, 65.2f, 1.0f }, { 2, 0.3, 62.65f, 0.4f }, { 2.4, 0.9, 60.24f } }, effectSeconds });
    return audio;
}

/** What most effects are heard with: drums for their punch, and chords for what they do to a tone. */
const StereoAudio& beatWithChords()
{
    static const auto audio = []
    {
        Phrase kick, snare, hat, chords;
        for (double bar : { 0.0, 2.0 })
        {
            for (double at : { 0.0, 1.25 })     kick.notes.push_back ({ bar + at, 0.3, 36 });
            for (double at : { 0.5, 1.5 })      snare.notes.push_back ({ bar + at, 0.2, 60 });
            for (int i = 0; i < 8; ++i)         hat.notes.push_back ({ bar + i * 0.25, 0.1, 60, i % 2 == 0 ? 0.6f : 0.35f });
        }

        for (float pitch : { 53.0f, 56.0f, 60.0f, 63.0f }) chords.notes.push_back ({ 0, 0.8, pitch });
        for (float pitch : { 51.0f, 55.0f, 58.0f, 62.0f }) chords.notes.push_back ({ 2, 0.8, pitch });

        auto mix = played ("device = drum\n\nmodel = Kick", kick);
        const std::pair<StereoAudio, float> others[] { { played ("device = drum\n\nmodel = Snare", snare), 0.6f }, { played ("device = drum\n\nmodel = Closed hat", hat), 0.4f },
                                                       { played ("device = wavetable", chords), 0.5f } };
        for (auto& [audio, level] : others)
            for (std::size_t i = 0; i < std::min (mix.left.size(), audio.left.size()); ++i)
            {
                mix.left[i] += level * audio.left[i];
                mix.right[i] += level * audio.right[i];
            }

        return mix;
    }();

    return audio;
}

const StereoAudio& soundFor (const presets::Preset& p)
{
    return presets::categoryOf (p) == "voice" || p.category == "mix vocal" ? voice() : beatWithChords();
}
}

StereoAudio sing (const Phrase& melody)
{
    return played ("device = wavetable\nosc1.table = Vowels\nosc1.position = 20%\nnoise.type = Breath\nnoise.level = -34dB\nmode = Legato\nglideTime = 40ms\nenv1.attack = 0.02s\nenv1.release = 0.08s\n"
                   "connections = LFO 1 > pitch .288st\nlfo1.rate = 5.4Hz\nlfo1.delay = 0.25s", melody);
}

double auditionSeconds (const presets::Preset& p, const PhraseFit& fit)
{
    return presets::playsNotes (p) || presets::isForNotes (p) ? phraseFor (p, fit).seconds : effectSeconds;
}

Status auditionPreset (const presets::Preset& p, const TakesAudio& take, const PhraseFit& fit)
{
    auto sound = PresetSound::create (p);
    if (! sound) return sound.error();

    sound->onBlock = [&] (const StereoAudio& audio, std::size_t start, std::size_t count)
    {
        return take (std::span (audio.left).subspan (start, count), std::span (audio.right).subspan (start, count));
    };

    if (sound->isInstrument() || sound->isForNotes()) sound->play (phraseFor (p, fit));
    else                                              sound->process (soundFor (p));
    return Ok {};
}
}
