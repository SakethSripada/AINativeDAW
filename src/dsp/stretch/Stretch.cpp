#include "Stretch.h"
#include "dsp/stretch/AttackGuard.h"
#include "dsp/stretch/HitStretcher.h"
#include "dsp/stretch/PartSplitter.h"
#include "dsp/stretch/PitchedRecording.h"
#include "dsp/stretch/VoiceStretcher.h"
#include <algorithm>
#include <cmath>
#include <optional>

namespace daw::dsp
{
namespace
{
/** Long, so that the notes of a chord don't beat against each other. */
int sizeForTones (double sampleRate)
{
    int size = 1024;
    while (size < sampleRate * 0.06) size *= 2;
    return size;
}
}

bool stretch (Recording& recording, const StretchSettings& s, const std::function<bool (const float* const*, int)>& add)
{
    constexpr int blockSize = 4096;
    const double faster = std::exp2 (s.semitones / 12.0);
    std::optional<PitchedRecording> pitched;
    if (s.semitones != 0) pitched.emplace (recording, faster);
    Recording& source = pitched ? *pitched : recording;

    const auto map = s.map.withInputDividedBy (faster);
    auto attacks = s.attacks;
    for (auto& a : attacks) a /= faster;

    std::optional<VoiceStretcher> voice;
    std::optional<PartSplitter> parts;
    std::optional<PhaseVocoder> tones;
    std::optional<HitStretcher> hits;
    std::optional<AttackGuard> guard;

    if (s.material == Material::voice) voice.emplace (source, map, faster);
    else if (s.material == Material::drums) hits.emplace (source, map, std::move (attacks));
    else
    {
        parts.emplace (source);
        const int size = sizeForTones (source.sampleRate());
        tones.emplace (parts->tones(), map, size);
        guard.emplace (source, map, attacks, size / 2);
        hits.emplace (parts->hits(), map, std::move (attacks));
    }

    std::vector<float> audio[Recording::maxChannels], more[Recording::maxChannels];
    for (auto* list : { &audio, &more })
        for (auto& channel : *list) channel.resize (blockSize);
    float* const pointers[] = { audio[0].data(), audio[1].data() };
    float* const others[] = { more[0].data(), more[1].data() };

    for (std::int64_t done = 0; done < s.frames;)
    {
        const auto n = (int) std::min<std::int64_t> (blockSize, s.frames - done);
        if (voice) voice->read (n, pointers);
        if (hits)  hits->read (n, pointers);

        if (tones)
        {
            tones->read (n, others);
            for (int c = 0; c < source.channels(); ++c)
                for (int i = 0; i < n; ++i) audio[c][(std::size_t) i] += more[c][(std::size_t) i];
            guard->process (pointers, n);
        }

        if (! add (pointers, n)) return false;
        done += n;
    }

    return true;
}
}
