#include "WarpCommands.h"
#include "base/Text.h"
#include "commands/Properties.h"
#include "commands/SongCommands.h"
#include "library/SoundName.h"
#include "model/Clips.h"

namespace daw::commands
{
namespace
{
using audioclips::Reading;

Result<te::WaveAudioClip*> audioClip (const Transaction& t, ClipRef ref)
{
    const auto clip = clips::find (t.project, ref.number);
    if (clip.number == 0) return Error { "there is no " + Ref (ref).toString() };
    if (clip.audio == nullptr) return Error { Ref (ref).toString() + " has notes; only audio clips have beats to find" };
    return clip.audio;
}

std::string tempoText (double bpm)          { return printNumber (std::round (bpm * 100.0) / 100.0, Unit::beatsPerMinute); }
std::string keyText (const MusicalKey& key) { return key.toText().toStdString(); }

std::string describe (const audio::FileAnalysis& a)
{
    std::string text = a.tempo > 0 ? tempoText (a.tempo) + (a.isSteady ? " steady" : " uneven") + ", bar 1 at " + printNumber (std::round (a.beats[(std::size_t) a.firstDownbeat] * 1000.0) / 1000.0, Unit::seconds)
                                   : "no beat found";
    if (a.tempo > 0 && a.beatsPerBar == 3) text += ", bars of three beats";
    text += a.material == dsp::Material::drums ? ", drums" : a.material == dsp::Material::voice ? ", a voice" : "";
    text += a.key ? ", " + keyText (*a.key) : ", no key found";
    if (const auto cents = std::round (a.tuning); a.key && std::abs (cents) >= 5) text += ", " + printNumber (std::abs (cents), Unit::none) + (cents < 0 ? " cents flat" : " cents sharp");
    return text;
}

/** The key in a file's name counts more than what was heard, so it is said when they differ. */
std::string nameSays (const std::optional<MusicalKey>& named, const audio::FileAnalysis& a)
{
    return named && a.key && keyText (*named) != keyText (*a.key) ? "; the file's name says " + keyText (*named) + ", which is what counts" : "";
}
}

namespace
{
/** Counts a tempo twice as fast or half as fast, whichever needs the least stretching. */
double levelFor (double tempo, double song)     { return std::exp2 (std::round (juce::jlimit (-1.0, 1.0, std::log2 (song / tempo)))); }
}

Reading withFoundBeats (const Project& project, const te::WaveAudioClip& clip, Reading r)
{
    const auto found = audio::analyze (audioclips::fileOf (clip));
    if (! found || (*found)->tempo <= 0) return r;

    const auto start = notation::fromBeats (clip.getStartBeat().inBeats());
    r.markers = (*found)->markers (levelFor ((*found)->tempo, songtime::tempoAt (project.edit(), start)));
    const auto beats = r.beats();
    r.fileTempo = beats.tempo();

    // Within a hundredth of a beat it is on the beat already.
    if (! r.reversed && ! r.loops) r.offset = std::max (r.offset, beats.secondsOfNumber (std::ceil (beats.numberAt (r.offset) - 0.01)));
    return r;
}

Result<Fit> fitTo (const Project& project, const juce::File& file, notation::Ticks at, bool withKey, Reading reading)
{
    const auto found = audio::analyze (file);
    if (! found) return found.error();
    const auto info = audioclips::examine (project.edit().engine, file);
    if (! info) return info.error();

    const auto& a = **found;
    const double song = songtime::tempoAt (project.edit(), at);
    Fit fit { reading, describe (a), true };
    auto& r = fit.reading;

    const bool isShort = a.seconds < 40;
    const auto agrees = [&] { const double octaves = std::log2 (*info->tempo / a.tempo); return std::abs (octaves - std::round (octaves)) < 0.06; };
    double level = 0;

    if (info->tempo && (isShort || a.tempo <= 0 || ! agrees()))
    {
        level = levelFor (*info->tempo, song);
        r.markers.clear();
        r.fileTempo = *info->tempo * level;
        r.loops = isShort;
        r.offset = 0;

        // Loops are cut to whole beats, and their names round the tempo.
        if (const double beats = a.seconds * r.fileTempo / 60.0; isShort && std::abs (beats - std::round (beats)) < 0.1 && beats >= 1) r.fileTempo = std::round (beats) * 60.0 / a.seconds;
        fit.summary = "named " + tempoText (*info->tempo) + ", " + fit.summary;
    }
    else if (a.tempo > 0)
    {
        level = levelFor (a.tempo, song);
        r.markers = a.markers (level);
        r.fileTempo = r.beats().tempo();

        // From the first bar, or from the bar that is nearest to where it started so far.
        const double bar = a.beatsPerBar;
        const auto beats = r.beats();
        const double downbeat = beats.beatsAt (a.beats[(std::size_t) a.firstDownbeat]), away = r.offset > 0 ? std::round ((beats.beatsAt (r.offset) - downbeat) / bar) * bar : 0.0;
        r.offset = std::max (0.0, beats.secondsAt (downbeat + away));

        // A loop repeats as many whole bars as there are, or beats if it is shorter than one.
        const double whole = std::floor (beats.beatsAt (a.seconds) - beats.beatsAt (r.offset) + 0.1), length = whole >= bar ? std::floor (whole / bar) * bar : whole;
        r.loops = a.isSteady && isShort && length >= 1;
        if (r.loops) r.loopTo = std::min (a.seconds, beats.secondsAt (beats.beatsAt (r.offset) + length));
    }

    if (level > 0)
    {
        r.followsTempo = true;
        r.speed = 1;
        r.loopFrom = r.loops ? r.offset : 0;
        if (! r.loops || r.markers.empty()) r.loopTo = 0;
        fit.summary += "; plays at " + tempoText (song) + (level == 1.0 ? "" : level > 1.0 ? ", counted twice as fast" : ", counted half as fast");
    }

    const auto named = library::factsFrom (file.getFileNameWithoutExtension()).key;
    const auto key = named ? named : a.key;
    fit.summary += nameSays (named, a);
    const auto songKey = MusicalKey::parse (project.edit().state.getChildWithName (ids::project)["key"].toString());

    if (withKey && key && songKey)
    {
        // Out of tune by less than this isn't heard, and leaves the sound as it is.
        const double tuning = a.key && std::abs (a.tuning) >= 5 ? -std::round (a.tuning) / 100.0 : 0.0;
        r.pitch = semitonesToFit (*key, *songKey) + tuning;
        fit.summary += "; pitch " + printNumber (r.pitch, Unit::semitones) + " for " + keyText (*songKey);
    }
    else if (withKey && key)
    {
        fit.summary += "; the song has no key to fit it to, set song.key first";
    }

    fit.isFound = level > 0 || key;
    return fit;
}

namespace
{
/** Reads the clip as wanted. One that played to the end of its file still does, although that
    comes earlier or later now, and one that becomes a loop goes round once. */
void read (Transaction& t, te::WaveAudioClip& clip, ClipRef ref, const Reading& reading)
{
    const auto before = clips::find (t.project, ref.number);
    const bool wasLoop = audioclips::readingOf (clip).loops, playsToEnd = ! wasLoop && audioclips::timingOf (clip).secondsAt (before.end() - 1) > audioclips::fileSeconds (clip) - 0.1;
    audioclips::setReading (t.project, clip, reading);
    if (! reading.loops && playsToEnd) audioclips::trim (t.project, clip, before.start, std::numeric_limits<notation::Ticks>::max() / 4);
    if (reading.loops && playsToEnd)
    {
        const auto timing = audioclips::timingOf (clip);
        const auto [from, to] = audioclips::loopOf (reading, audioclips::fileSeconds (clip));
        audioclips::trim (t.project, clip, before.start, before.start + (notation::Ticks) std::llround (timing.ticksAt (to) - timing.ticksAt (from)));
    }

    if (const auto now = clips::find (t.project, ref.number); now.length != before.length)
        t.changed (ref, "len", notation::printTicks (before.length), notation::printTicks (now.length));
}

/** The clip, if it can be fitted: what it is reversed from has to be found first. */
Result<te::WaveAudioClip*> fittable (const Transaction& t, ClipRef ref)
{
    const auto clip = audioClip (t, ref);
    if (clip && audioclips::readingOf (**clip).reversed) return Error { Ref (ref).toString() + " is reversed; fit it first and reverse it then" };
    return clip;
}
}

Result<Ok> AudioFit::run (Transaction& t, const Args& a)
{
    for (auto ref : a.clips)
    {
        const auto clip = fittable (t, ref);
        if (! clip) return clip.error();
        const auto file = audioclips::fileOf (**clip);
        const auto fit = fitTo (t.project, file, clips::find (t.project, ref.number).start, a.key.value_or (true), audioclips::readingOf (**clip));
        if (! fit) return fit.error();
        if (! fit->isFound) return Error { "'" + file.getFileName().toStdString() + "' has no beat or key that could be found; set its tempo yourself, or use it as it is" };

        read (t, **clip, ref, fit->reading);
        t.changed (ref, "fit", {}, fit->summary);
        t.notice (Ref (ref).toString() + ": " + fit->summary);
    }

    return Ok {};
}

Result<Ok> AudioLead::run (Transaction& t, const Args& a)
{
    const auto clip = fittable (t, a.clip);
    if (! clip) return clip.error();
    const auto file = audioclips::fileOf (**clip);
    const auto found = audio::analyze (file);
    if (! found) return found.error();

    const auto info = audioclips::examine (t.project.edit().engine, file);
    const double tempo = (*found)->tempo > 0 ? (*found)->tempo : info && info->tempo ? *info->tempo : 0;
    if (tempo <= 0) return Error { "'" + file.getFileName().toStdString() + "' has no beat that could be found; set song.tempo yourself" };

    const auto set = [&] (std::string_view name, const std::string& value) { return setProperty (t, { Kind::song }, *findProperty (t.project, { Kind::song }, name), value); };
    noticeRemoved (t, songtime::temposOf (t.project.edit()), 1, std::numeric_limits<notation::Ticks>::max());
    songtime::setTempos (t.project, {});
    if (auto status = set ("tempo", tempoText (tempo)); ! status) return status;

    // Bars that were chosen for the song by hand stay if the clip has as many beats.
    if (const auto beats = (*found)->tempo > 0 ? (*found)->beatsPerBar : 4; (beats == 3) != (songtime::barsOf (t.project.edit()).changes().front().meter.bar() == 3 * notation::ticksPerBeat))
        if (auto status = set ("meter", beats == 3 ? "3/4" : "4/4"); ! status) return status;

    const auto named = library::factsFrom (file.getFileNameWithoutExtension()).key;
    const auto key = named ? named : (*found)->key;
    if (key)
        if (auto status = set ("key", keyText (*key)); ! status) return status;

    // A shift into the key that the song had so far would leave the clip out of tune with the one it gives.
    const auto before = audioclips::readingOf (**clip);
    const auto fit = fitTo (t.project, file, clips::find (t.project, a.clip.number).start, key.has_value(), before);
    if (! fit) return fit.error();
    read (t, **clip, a.clip, fit->reading);
    t.notice (Ref (a.clip).toString() + " leads: " + describe (**found) + nameSays (named, **found)
                  + (fit->reading.pitch != before.pitch ? "; its pitch is " + printNumber (fit->reading.pitch, Unit::semitones) + " now" : ""));
    return Ok {};
}

Result<std::string> describeAnalysis (const Project& p, Ref ref)
{
    const auto clip = clips::find (p, ref.number);
    if (clip.audio == nullptr) return Error { ref.toString() + " has notes; only audio clips can be analyzed" };
    const auto found = audio::analyze (audioclips::fileOf (*clip.audio));
    if (! found) return found.error();
    return ref.toString() + " " + describe (**found);
}

void addWarpCommands (Registry& r)       { r.add<AudioFit>(); r.add<AudioLead>(); }
}
