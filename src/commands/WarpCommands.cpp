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

/** How many beats the song is into a bar, or only into a beat if its bars have another length than those of the file. */
double phaseAt (const Project& project, notation::Ticks at, int beatsPerBar)
{
    const auto bars = project.bars();
    const auto into = at - bars.startOf (bars.barAt (at));
    const bool isAlike = bars.at (at).meter.bar() == beatsPerBar * notation::ticksPerBeat;
    return notation::toBeats (isAlike ? into : into % notation::ticksPerBeat);
}

/** Lets a loop repeat as many whole bars as there are, or beats if it is shorter than one. False if there is not even one beat. */
bool loopBars (Reading& r, const audio::FileAnalysis& a, double from)
{
    const double bar = a.beatsPerBar;
    const auto beats = r.beats();
    const double whole = std::floor (beats.beatsAt (a.seconds) - beats.beatsAt (from) + 0.1), length = whole >= bar ? std::floor (whole / bar) * bar : whole;
    if (length < 1) return false;
    r.loopFrom = from;
    r.loopTo = std::min (a.seconds, beats.secondsAt (beats.beatsAt (from) + length));
    return true;
}
}

Reading withFoundBeats (const Project& project, const te::WaveAudioClip& clip, Reading r)
{
    const auto found = audio::analyze (audioclips::fileOf (clip));
    if (! found || (*found)->tempo <= 0) return r;

    const auto& a = **found;
    const auto start = notation::fromBeats (clip.getStartBeat().inBeats());
    r.markers = a.markers (levelFor (a.tempo, songtime::tempoAt (project.edit(), start)));
    const auto beats = r.beats();
    r.fileTempo = beats.tempo();
    if (r.reversed) return r;

    if (r.loops && r.loopFrom <= 0 && r.loopTo <= 0 && loopBars (r, a, a.beats[(std::size_t) a.firstDownbeat]))
    {
        r.offset = beats.secondsAt (beats.beatsAt (r.loopFrom) + phaseAt (project, start, a.beatsPerBar));
        return r;
    }

    if (r.loops) return r;

    // The next place that is as far into a beat as the song is there, or into a bar if that is no further than a beat.
    const auto next = [&] (double cycle)
    {
        const double into = std::fmod (phaseAt (project, start, a.beatsPerBar), cycle), number = beats.numberAt (r.offset) - 1.0 - into;
        return beats.secondsOfNumber (std::ceil (number / cycle - 0.01) * cycle + 1.0 + into);      // it can be there already, nearly
    };
    const double onBeat = next (1.0), onBar = next (a.beatsPerBar);
    r.offset = std::max (r.offset, onBar - r.offset <= 60.0 / a.tempo ? onBar : onBeat);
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
        r.offset = r.loops ? r.beats().secondsAt (std::fmod (phaseAt (project, at, 4), a.seconds * r.fileTempo / 60.0)) : 0;
        fit.summary = "named " + tempoText (*info->tempo) + ", " + fit.summary;
    }
    else if (a.tempo > 0)
    {
        level = levelFor (a.tempo, song);
        r.markers = a.markers (level);
        r.fileTempo = r.beats().tempo();

        // From the first bar, or from the bar that is nearest to where it started so far, and as far into it as the
        // song is there.
        const double bar = a.beatsPerBar, phase = phaseAt (project, at, a.beatsPerBar);
        const auto beats = r.beats();
        double first = beats.beatsAt (a.beats[(std::size_t) a.firstDownbeat]);
        if (r.offset > 0) first += std::round ((beats.beatsAt (r.offset) - phase - first) / bar) * bar;
        while (first + phase < 0) first += bar;
        r.offset = beats.secondsAt (first + phase);
        while (first < 0) first += bar;
        r.loops = a.isSteady && isShort && loopBars (r, a, beats.secondsAt (first));
    }

    if (level > 0)
    {
        r.followsTempo = true;
        r.speed = 1;
        if (! r.loops || r.markers.empty()) r.loopFrom = r.loopTo = 0;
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
    auto clip = fittable (t, a.clip);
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
    {
        const auto isOnBar = [&] (const clips::Clip& c) { const auto bars = t.project.bars(); return bars.startOf (bars.barAt (c.start)) == c.start; };
        std::vector<int> onBars;
        for (auto& c : clips::all (t.project)) if (isOnBar (c)) onBars.push_back (c.number);
        if (auto status = set ("meter", beats == 3 ? "3/4" : "4/4"); ! status) return status;

        // The clip starts where a bar does now. What else stood on one stays at its time.
        const auto own = clips::find (t.project, a.clip.number);
        const auto bars = t.project.bars();
        const int bar = bars.barAt (own.start);
        const auto line = own.start - bars.startOf (bar) < bars.startOf (bar + 1) - own.start ? bars.startOf (bar) : bars.startOf (bar + 1);
        if (line != own.start)
        {
            clips::move (t.project, own, line);
            t.changed (a.clip, "at", notation::printPosition (bars.toPosition (own.start)), notation::printPosition (bars.toPosition (line)));
        }

        std::erase_if (onBars, [&] (int n) { return n == a.clip.number || isOnBar (clips::find (t.project, n)); });
        if (! onBars.empty()) t.notice (std::to_string (onBars.size()) + (onBars.size() == 1 ? " other clip doesn't" : " other clips don't") + " start on a bar any more, as the bars have another length");
    }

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
