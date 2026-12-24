#include "PresetAudition.h"
#include "devices/Catalog.h"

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

/** What effects are heard with: drums for their punch, and chords for what they do to a tone. */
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
}

double auditionSeconds (const presets::Preset& p)
{
    return devices::findType (p.device)->create()->isInstrument() ? phraseFor (p).seconds : effectSeconds;
}

Status auditionPreset (const presets::Preset& p, const TakesAudio& take)
{
    auto sound = PresetSound::create (p);
    if (! sound) return sound.error();

    sound->onBlock = [&] (const StereoAudio& audio, std::size_t start, std::size_t count)
    {
        return take (std::span (audio.left).subspan (start, count), std::span (audio.right).subspan (start, count));
    };

    if (sound->isInstrument()) sound->play (phraseFor (p));
    else                       sound->process (beatWithChords());
    return Ok {};
}
}
