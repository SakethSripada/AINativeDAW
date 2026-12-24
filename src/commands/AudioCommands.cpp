#include "AudioCommands.h"
#include "base/Text.h"
#include "commands/WarpCommands.h"
#include "commands/Properties.h"
#include "model/Clips.h"
#include "model/SongTime.h"

namespace daw::commands
{
namespace
{
using audioclips::Reading;

te::WaveAudioClip& clipAt (const Project& p, Ref ref)       { return *clips::find (p, ref.number).audio; }
Reading readingAt (const Project& p, Ref ref)               { return audioclips::readingOf (clipAt (p, ref)); }

/** Changes how the clip reads its file. The length can change with it, and that is said too. */
template <class Change>
void changeReading (Transaction& t, Ref ref, Change&& change)
{
    const auto before = clips::find (t.project, ref.number);
    auto reading = audioclips::readingOf (*before.audio);
    change (reading);
    audioclips::setReading (t.project, *before.audio, reading);

    if (const auto now = clips::find (t.project, ref.number); now.length != before.length)
        t.changed (ref, "len", notation::printTicks (before.length), notation::printTicks (now.length));
}

/** A tempo at which the file is a whole number of beats, if this one is nearly that. */
double wholeBeats (double tempo, double seconds)
{
    const double beats = seconds * tempo / 60.0, whole = std::round (beats);
    return whole >= 1.0 && std::abs (beats - whole) < 0.1 ? whole * 60.0 / seconds : tempo;
}

PropertyInfo fadeProperty (std::string name, std::string doc, te::TimeDuration (te::AudioClipBase::*get)() const, bool (te::AudioClipBase::*set) (te::TimeDuration))
{
    return numberProperty (Kind::clip, std::move (name), std::move (doc), { 0, 60000, Unit::milliseconds },
                           [get] (const Project& p, Ref ref) { return (clipAt (p, ref).*get)().inSeconds() * 1000.0; },
                           [set] (Transaction& t, Ref ref, double ms) { (clipAt (t.project, ref).*set) (te::TimeDuration::fromSeconds (ms / 1000.0)); });
}

PropertyInfo fadeCurveProperty (std::string name, std::string doc, te::AudioFadeCurve::Type (te::AudioClipBase::*get)() const, void (te::AudioClipBase::*set) (te::AudioFadeCurve::Type))
{
    return choiceProperty (Kind::clip, std::move (name), std::move (doc), { "linear", "round", "hollow", "smooth" },
                           [get] (const Project& p, Ref ref) { return (int) (clipAt (p, ref).*get)() - (int) te::AudioFadeCurve::linear; },
                           [set] (Transaction& t, Ref ref, int index) { (clipAt (t.project, ref).*set) ((te::AudioFadeCurve::Type) (index + (int) te::AudioFadeCurve::linear)); });
}

PropertyInfo loopProperty (std::string name, std::string doc, double Reading::* place)
{
    auto property = numberProperty (Kind::clip, std::move (name), std::move (doc), { 0, 36000, Unit::seconds },
        [place] (const Project& p, Ref ref) { return readingAt (p, ref).*place; },
        [place] (Transaction& t, Ref ref, double seconds) { changeReading (t, ref, [=] (Reading& r) { r.*place = seconds; }); });

    property.set = [place, set = property.set] (Transaction& t, Ref ref, const std::string& text) -> Status
    {
        const double total = audioclips::fileSeconds (clipAt (t.project, ref));
        const bool isStart = place == &Reading::loopFrom;

        if (const auto seconds = parseNumber (text, Unit::seconds); seconds && *seconds > 0 && total > 0)
        {
            if (*seconds > total + 0.001) return Error { "the file is only " + printNumber (total, Unit::seconds) + " long" };

            // The other end may be about to change too, so it only counts when it makes a part with this one.
            const auto r = readingAt (t.project, ref);
            const double from = isStart ? *seconds : r.loopFrom, to = isStart ? (r.loopTo > from ? std::min (r.loopTo, total) : total) : *seconds;
            if (to >= from && to - from < audioclips::shortestLoop) return Error { "that leaves nothing to loop; the part has to last " + printNumber (audioclips::shortestLoop, Unit::seconds) + " or more" };
        }

        return set (t, ref, text);
    };

    return property;
}

std::vector<PropertyInfo> makeProperties()
{
    std::vector<PropertyInfo> list;

    list.push_back (textProperty (Kind::clip, "name", "Name of the audio clip",
        [] (const Project& p, Ref ref) { return p.nameOf (ref); },
        [] (Transaction& t, Ref ref, const std::string& name) -> Status { clipAt (t.project, ref).setName (juce::String::fromUTF8 (name.c_str())); return Ok {}; }));

    list.push_back (textProperty (Kind::clip, "file", "Whole path of the audio file",
        [] (const Project& p, Ref ref) { return audioclips::fileOf (clipAt (p, ref)).getFullPathName().toStdString(); },
        [] (Transaction& t, Ref ref, const std::string& path) -> Status
        {
            const auto file = readFilePath (t, path);
            if (! file) return file.error();
            if (const auto info = audioclips::examine (t.project.edit().engine, *file); ! info) return info.error();
            audioclips::setFile (t.project, clipAt (t.project, ref), *file);
            return Ok {};
        }));

    list.push_back (numberProperty (Kind::clip, "gain", "Level of the clip", { -60, 24, Unit::decibels },
        [] (const Project& p, Ref ref) { return (double) clipAt (p, ref).getGainDB(); },
        [] (Transaction& t, Ref ref, double dB) { clipAt (t.project, ref).setGainDB ((float) dB); }));

    list.push_back (fadeProperty ("fadeIn", "Time the start takes to fade in", &te::AudioClipBase::getFadeIn, &te::AudioClipBase::setFadeIn));
    list.push_back (fadeProperty ("fadeOut", "Time the end takes to fade out", &te::AudioClipBase::getFadeOut, &te::AudioClipBase::setFadeOut));

    list.push_back (fadeCurveProperty ("fadeInCurve", "How the level rises over the fade in: round is louder on the way, hollow quieter, smooth gentle at both ends", &te::AudioClipBase::getFadeInType, &te::AudioClipBase::setFadeInType));
    list.push_back (fadeCurveProperty ("fadeOutCurve", "How the level falls over the fade out, in the same words", &te::AudioClipBase::getFadeOutType, &te::AudioClipBase::setFadeOutType));

    list.push_back (numberProperty (Kind::clip, "offset", "How far into the file it starts", { 0, 36000, Unit::seconds },
        [] (const Project& p, Ref ref) { return readingAt (p, ref).offset; },
        [] (Transaction& t, Ref ref, double seconds) { changeReading (t, ref, [=] (Reading& r) { r.offset = seconds; }); }));

    list.push_back (toggleProperty (Kind::clip, "loop", "Start again when the clip is longer: the part of the file that it plays now, in whole bars if it follows",
        [] (const Project& p, Ref ref) { return readingAt (p, ref).loops; },
        [] (Transaction& t, Ref ref, bool on) { changeReading (t, ref, [&] (Reading& r)
        {
            if (on && ! r.loops && r.loopFrom <= 0 && r.loopTo <= 0)
                std::tie (r.loopFrom, r.loopTo) = audioclips::partToLoop (clipAt (t.project, ref), notation::toBeats (t.project.bars().at (clips::find (t.project, ref.number).start).meter.bar()));
            r.loops = on;
        }); }));

    list.push_back (toggleProperty (Kind::clip, "follow", "Stretch the file from its own tempo to the song's. Finds that tempo, if there is one, when nobody has said it",
        [] (const Project& p, Ref ref) { return readingAt (p, ref).followsTempo; },
        [] (Transaction& t, Ref ref, bool on) { changeReading (t, ref, [&] (Reading& r)
        {
            if (on && r.isTempoAssumed) r = withFoundBeats (t.project, clipAt (t.project, ref), r);
            r.followsTempo = on;
            r.isTempoAssumed = r.isTempoAssumed && ! on;
        }); }));

    list.push_back (numberProperty (Kind::clip, "tempo", "The file's own tempo, for follow. Setting it takes the place of warp markers, except for the first", { 20, 400, Unit::beatsPerMinute },
        [] (const Project& p, Ref ref) { return readingAt (p, ref).fileTempo; },
        [] (Transaction& t, Ref ref, double tempo) { changeReading (t, ref, [=] (Reading& r) { r.fileTempo = tempo; r.isTempoAssumed = false; if (r.markers.size() > 1) r.markers.resize (1); }); }));

    list.push_back (textProperty (Kind::clip, "warp", "Where beats are in the file, counted from 1: '0.41s=1 21.05s=33'. Empty when the tempo is the same all through and starts with the file",
        [] (const Project& p, Ref ref) { return printMarkers (readingAt (p, ref).markers); },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            const auto markers = parseMarkers (text);
            if (! markers) return markers.error();
            const double seconds = audioclips::fileSeconds (clipAt (t.project, ref));
            if (! markers->empty() && markers->back().seconds > seconds) return Error { "the file is only " + printNumber (seconds, Unit::seconds) + " long" };

            changeReading (t, ref, [&] (Reading& r)
            {
                r.markers = *markers;
                r.fileTempo = r.beats().tempo();
                if (! markers->empty()) r.followsTempo = true;
            });

            return Ok {};
        }));

    list.push_back (loopProperty ("loopFrom", "Start of the part of the file that loops", &Reading::loopFrom));

    list.push_back (loopProperty ("loopTo", "End of the part of the file that loops; 0 for the end of the file", &Reading::loopTo));

    auto speed = numberProperty (Kind::clip, "speed", "Speed of a clip that doesn't follow the song", { 25, 400, Unit::percent },
        [] (const Project& p, Ref ref) { return readingAt (p, ref).speed * 100.0; },
        [] (Transaction& t, Ref ref, double percent) { changeReading (t, ref, [=] (Reading& r) { r.speed = percent / 100.0; }); });

    speed.set = [set = speed.set] (Transaction& t, Ref ref, const std::string& text) -> Status
    {
        if (readingAt (t.project, ref).followsTempo) return Error { "it follows the song's tempo; set follow = off first" };
        return set (t, ref, text);
    };

    list.push_back (std::move (speed));

    list.push_back (toggleProperty (Kind::clip, "keepPitch", "Off changes the pitch with the speed, like a record. Always on while it follows the song",
        [] (const Project& p, Ref ref) { return readingAt (p, ref).keepsPitch; },
        [] (Transaction& t, Ref ref, bool on) { changeReading (t, ref, [=] (Reading& r) { r.keepsPitch = on; }); }));

    list.push_back (numberProperty (Kind::clip, "pitch", "Shifts the pitch without changing the speed", { -24, 24, Unit::semitones },
        [] (const Project& p, Ref ref) { return readingAt (p, ref).pitch; },
        [] (Transaction& t, Ref ref, double semitones) { changeReading (t, ref, [=] (Reading& r) { r.pitch = semitones; }); }));

    list.push_back (choiceProperty (Kind::clip, "stretch", "How it is stretched, for a new tempo or pitch: drums keep their attacks, a voice its vowels, a song both tones and hits. auto listens to the file",
        { "auto", "drums", "voice", "song" },
        [] (const Project& p, Ref ref) { const auto material = audioclips::materialOf (clipAt (p, ref)); return material ? (int) *material + 1 : 0; },
        [] (Transaction& t, Ref ref, int index) { audioclips::setMaterial (t.project, clipAt (t.project, ref), index > 0 ? std::optional ((dsp::Material) (index - 1)) : std::nullopt); }));

    list.push_back (toggleProperty (Kind::clip, "reverse", "Play the clip backward",
        [] (const Project& p, Ref ref) { return readingAt (p, ref).reversed; },
        [] (Transaction& t, Ref ref, bool on) { audioclips::setReversed (t.project, clipAt (t.project, ref), on); }));

    return list;
}

/** Whether a new clip would have this value, so that lists can leave it out. */
bool isUsual (const PropertyInfo& property, const std::string& value)
{
    if (property.name == "warp")      return value.empty();
    if (property.name == "keepPitch") return value == "on";
    if (property.name == "stretch")   return value == "auto";
    if (property.type == PropertyInfo::Type::choice) return value == "linear";
    if (property.name == "speed")     return value == "100%";
    if (property.type == PropertyInfo::Type::toggle) return value == "off";
    return value == printNumber (0, property.unit);
}
}

Result<juce::File> readFilePath (const Transaction& t, const std::string& text)
{
    const auto path = juce::String::fromUTF8 (text.c_str());
    if (! juce::File::isAbsolutePath (path)) return Error { "write the whole path, starting at the root" };

    // Asked first, so that the answer doesn't tell whether the file exists.
    const juce::File file (path);
    if (t.mayUseFile && ! t.mayUseFile (file)) return Error { "agents may not use files there; the user can allow the folder" };
    return file;
}

namespace
{
/** How a new clip reads its file. */
Result<Reading> readingFor (const Project& project, const juce::File& file, notation::Ticks start, const audioclips::FileInfo& info, std::optional<double> tempo, bool isFitted, std::string& found)
{
    if (isFitted)
    {
        auto fit = fitTo (project, file, start, true);
        if (! fit) return fit.error();
        if (! fit->isFound) fit->reading.fileTempo = songtime::tempoAt (project.edit(), start);      // as it is; not every sound has a beat
        fit->reading.isTempoAssumed = ! fit->reading.followsTempo;
        found = fit->summary;
        return std::move (fit->reading);
    }

    Reading reading;
    reading.followsTempo = reading.loops = tempo || info.tempo;
    reading.fileTempo = reading.followsTempo ? wholeBeats (tempo ? *tempo : *info.tempo, info.seconds) : songtime::tempoAt (project.edit(), start);
    reading.isTempoAssumed = ! reading.followsTempo;
    return reading;
}
}

std::optional<notation::Ticks> lengthWhenAdded (const Project& project, const juce::File& file, notation::Ticks at, std::optional<double> tempo, bool fit)
{
    if (fit && audio::knownAnalysis (file) == nullptr) return {};
    const auto info = audioclips::examine (project.edit().engine, file);
    if (! info) return {};
    std::string found;
    const auto reading = readingFor (project, file, at, *info, tempo, fit, found);
    return reading ? std::optional (audioclips::lengthOf (project.edit(), at, *reading, info->seconds)) : std::nullopt;
}

Result<ClipRef> AudioAdd::run (Transaction& t, const Args& a)
{
    auto* owner = t.project.track (a.track.number);
    if (owner == nullptr) return Error { "there is no " + Ref (a.track).toString() };
    auto* track = dynamic_cast<te::AudioTrack*> (owner);
    if (track == nullptr) return Error { Ref (a.track).toString() + " is a group; audio goes on one of its tracks" };

    const auto file = readFilePath (t, a.file);
    if (! file) return file.error();
    const auto info = audioclips::examine (t.project.edit().engine, *file);
    if (! info) return info.error();

    const auto start = t.project.toTicks (a.at);
    std::string found;
    const auto reading = readingFor (t.project, *file, start, *info, a.tempo, a.fit.value_or (false), found);
    if (! reading) return reading.error();
    if (! found.empty()) t.notice (file->getFileName().toStdString() + ": " + found);

    const auto* clip = audioclips::add (t.project, *track, *file, file->getFileNameWithoutExtension(), start, a.len ? std::optional (a.len->from (t.project.bars(), start)) : std::nullopt, *reading);
    if (clip == nullptr) return Error { "the clip could not be added" };

    const ClipRef ref { Project::numberOf (clip->state) };
    t.added (ref);
    if (auto status = settleOver (t, { ref }, a.over); ! status) return status.error();
    return ref;
}

const std::vector<PropertyInfo>& audioClipProperties()
{
    static const auto properties = makeProperties();
    return properties;
}

std::string describeAudioClip (const Project& p, Ref ref)
{
    const auto clip = clips::find (p, ref.number);
    std::string text = ref.toString() + " " + notation::printPosition (p.toPosition (clip.start)) + ".." + notation::printPosition (p.toPosition (clip.end()))
                         + " audio " + quoteText (clips::nameOf (clip)) + " on=" + Ref { Kind::track, Project::numberOf (clip.audio->getClipTrack()->state) }.toString();

    for (auto& property : audioClipProperties())
    {
        if (property.name == "name" || property.name == "file" || (property.name == "tempo" && ! clip.audio->getAutoTempo())) continue;
        const auto current = property.get (p, ref);
        if (isUsual (property, current)) continue;

        // A song that wasn't played to a click has hundreds of markers.
        const auto markers = property.name == "warp" ? std::count (current.begin(), current.end(), '=') : 0;
        text += " " + property.name + "=" + (markers > 4 ? std::to_string (markers) + " markers" : markers > 0 ? "'" + current + "'" : current);
    }

    return text + (clip.mute ? " mute" : "") + (audioclips::isMissing (*clip.audio) ? " (file is missing)" : "");
}

void addAudioCommands (Registry& r)     { r.add<AudioAdd>(); }
}
