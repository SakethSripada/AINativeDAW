#include "AudioEditCommands.h"
#include "audio/FileAnalysis.h"
#include "base/Text.h"
#include "commands/Properties.h"
#include "model/AudioClips.h"
#include "model/Clips.h"

namespace daw::commands
{
namespace
{
using audioclips::Reading;
using Marker = FileBeats::Marker;

constexpr double samePlace = 0.002, reachOfAttack = 0.03, reachOfPin = 0.05;        // seconds

Result<te::WaveAudioClip*> audioClip (const Transaction& t, ClipRef ref)
{
    const auto clip = clips::find (t.project, ref.number);
    if (clip.number == 0) return Error { "there is no " + Ref (ref).toString() };
    if (clip.audio == nullptr) return Error { Ref (ref).toString() + " has notes; this is for audio clips" };
    return clip.audio;
}

/** One that isn't reversed, because pins are places in the file as it is. */
Result<te::WaveAudioClip*> pinnable (const Transaction& t, ClipRef ref)
{
    const auto clip = audioClip (t, ref);
    if (clip && audioclips::readingOf (**clip).reversed) return Error { Ref (ref).toString() + " is reversed; turn reverse off, move its beats and reverse it again" };
    return clip;
}

/** Changes the beats of a clip, and says what became of them and of its length. */
Status readWith (Transaction& t, te::WaveAudioClip& clip, ClipRef ref, const Reading& reading)
{
    const auto before = audioclips::readingOf (clip);
    const auto length = clips::find (t.project, ref.number).length;
    if (const auto valid = parseMarkers (printMarkers (reading.markers)); ! valid) return valid.error();
    audioclips::setReading (t.project, clip, reading);

    if (before.markers != reading.markers) t.changed (ref, "warp", shortened (printMarkers (before.markers)), shortened (printMarkers (reading.markers)));
    if (before.fileTempo != reading.fileTempo) t.changed (ref, "tempo", printNumber (before.fileTempo, Unit::beatsPerMinute), printNumber (reading.fileTempo, Unit::beatsPerMinute));
    if (const auto now = clips::find (t.project, ref.number).length; now != length) t.changed (ref, "len", notation::printTicks (length), notation::printTicks (now));
    return Ok {};
}

/** The first and the last second of the file that the clip plays, or goes around. */
std::pair<double, double> partPlayed (const te::WaveAudioClip& clip)
{
    const auto r = audioclips::readingOf (clip);
    const double total = audioclips::fileSeconds (clip);
    if (r.loops) return audioclips::loopOf (r, total);
    const auto place = audioclips::placeOf (clip);
    const auto start = notation::fromBeats (clip.getStartBeat().inBeats());
    return { r.offset, std::min (total, audioclips::timingOf (clip).secondsAt (start + place.length)) };
}
}

Result<Ok> AudioPin::run (Transaction& t, const Args& a)
{
    const auto clip = pinnable (t, a.clip);
    if (! clip) return clip.error();
    const double total = audioclips::fileSeconds (**clip);
    if (total <= 0) return Error { "its file is missing" };
    if (a.at > total) return Error { "the file is only " + printNumber (total, Unit::seconds) + " long" };

    double at = a.at;
    if (! a.exact.value_or (false))
        if (const auto found = audio::analyze (audioclips::fileOf (**clip)))
            for (double attack : (*found)->attacks)
                if (std::abs (attack - a.at) < reachOfAttack && (at == a.at || std::abs (attack - a.at) < std::abs (at - a.at))) at = attack;

    auto r = audioclips::readingOf (**clip);
    const auto beats = r.beats();
    const double beat = a.beat.value_or (std::round (beats.numberAt (at)));
    auto& markers = r.markers;
    std::erase_if (markers, [&] (auto& m) { return std::abs (m.seconds - at) < samePlace; });

    // Only what is beside the pin gives way: the clip begins and ends on the beats that it did.
    const auto [first, last] = partPlayed (**clip);
    const auto hold = [&] (double seconds) { markers.push_back ({ seconds, beats.numberAt (seconds) }); };
    if (first < at - samePlace && std::ranges::none_of (markers, [&] (auto& m) { return m.seconds < at; })) hold (first);
    if (last > at + samePlace && std::ranges::none_of (markers, [&] (auto& m) { return m.seconds > at; }))  hold (last);

    markers.push_back ({ at, beat });
    std::ranges::sort (markers, {}, &Marker::seconds);
    r.fileTempo = r.beats().tempo();
    r.followsTempo = true;
    return readWith (t, **clip, a.clip, r);
}

Result<Ok> AudioUnpin::run (Transaction& t, const Args& a)
{
    const auto clip = pinnable (t, a.clip);
    if (! clip) return clip.error();
    auto r = audioclips::readingOf (**clip);
    if (r.markers.empty()) return Error { Ref (a.clip).toString() + " has no pins" };

    if (a.at)
    {
        const auto nearest = std::ranges::min_element (r.markers, {}, [&] (auto& m) { return std::abs (m.seconds - *a.at); });
        if (std::abs (nearest->seconds - *a.at) > reachOfPin) return Error { "there is no pin at " + printNumber (*a.at, Unit::seconds) + "; the nearest is at " + printNumber (nearest->seconds, Unit::seconds) };
        r.markers.erase (nearest);
        if (r.markers.size() > 1) r.fileTempo = r.beats().tempo();
    }
    else r.markers.clear();

    return readWith (t, **clip, a.clip, r);
}

Result<Ok> AudioRecount::run (Transaction& t, const Args& a)
{
    if (a.by != "double" && a.by != "half") return Error { "by is double or half" };
    const double factor = a.by == "double" ? 2.0 : 0.5;

    for (auto ref : a.clips)
    {
        const auto clip = audioClip (t, ref);
        if (! clip) return clip.error();
        auto r = audioclips::readingOf (**clip);
        if (r.isTempoAssumed)
            if (const auto found = audio::analyze (audioclips::fileOf (**clip)); found && (*found)->tempo > 0) r.fileTempo = (*found)->tempo;
        r.isTempoAssumed = false;
        r.fileTempo *= factor;
        if (r.fileTempo < 20 || r.fileTempo > 400) return Error { Ref (ref).toString() + " would be at " + printNumber (r.fileTempo, Unit::beatsPerMinute) + "; 20..400bpm is possible" };
        for (auto& m : r.markers) m.beat = 1 + (m.beat - 1) * factor;
        if (auto status = readWith (t, **clip, ref, r); ! status) return status;
    }

    return Ok {};
}

Result<Ok> AudioNormalize::run (Transaction& t, const Args& a)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    for (auto ref : a.clips)
    {
        const auto clip = audioClip (t, ref);
        if (! clip) return clip.error();
        const auto file = audioclips::fileOf (**clip);
        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr) return Error { "'" + file.getFileName().toStdString() + "' is missing or can't be read as audio" };

        auto [from, to] = partPlayed (**clip);
        const double total = audioclips::fileSeconds (**clip);
        if (audioclips::readingOf (**clip).reversed) { const double end = total - from; from = total - to; to = end; }

        std::array<juce::Range<float>, 2> levels;
        const auto first = (juce::int64) (from * reader->sampleRate);
        reader->readMaxLevels (first, (juce::int64) (to * reader->sampleRate) - first, levels.data(), std::min (2, (int) reader->numChannels));
        float peak = 0;
        for (auto& level : levels) peak = std::max ({ peak, std::abs (level.getStart()), std::abs (level.getEnd()) });
        if (peak < 1.0e-5f) return Error { Ref (ref).toString() + " is silent" };

        const double gain = std::clamp (a.to.value_or (-0.3) - (double) juce::Decibels::gainToDecibels (peak, -120.0f), -60.0, 24.0);
        if (auto status = setProperty (t, ref, *findProperty (t.project, ref, "gain"), printNumber (std::round (gain * 100.0) / 100.0, Unit::decibels)); ! status) return status;
    }

    return Ok {};
}

void addAudioEditCommands (Registry& r)
{
    r.add<AudioPin>();
    r.add<AudioUnpin>();
    r.add<AudioRecount>();
    r.add<AudioNormalize>();
}
}
