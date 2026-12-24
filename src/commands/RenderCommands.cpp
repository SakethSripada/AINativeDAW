#include "RenderCommands.h"
#include "audio/AudioFiles.h"
#include "commands/Properties.h"
#include "commands/TrackCommands.h"
#include "dsp/stretch/PartSplitter.h"
#include "engine/EngineHost.h"
#include "engine/TrackRender.h"
#include "model/Clips.h"
#include "model/SongTime.h"
#include <set>

namespace daw::commands
{
namespace
{
using notation::Ticks;
using Tap = TrackRenderRequest::Tap;

struct Sound { juce::File file; Ticks length = 0; };

/** That of the sound card, as nothing is gained by another. */
double sampleRateOf (te::Engine& engine)
{
    const double rate = engine.getDeviceManager().getSampleRate();
    return rate >= 44100 ? rate : 48000.0;
}

/** A name for a new file beside the project that no other has. */
juce::File newFile (const te::Edit& edit, const std::string& name)
{
    return recordingFolder (edit).getSiblingFile ("Rendered").getNonexistentChildFile (juce::File::createLegalFileName (juce::String::fromUTF8 (name.c_str())), ".wav", true);
}

/** Renders into a new file beside the project. A copy that only checks a script gets a clip without one. */
Result<Sound> render (Transaction& t, TrackRenderRequest request, const std::string& name)
{
    if (t.project.isCopyForChecking()) return Sound { {}, request.to - request.from };

    auto& edit = t.project.edit();
    request.sampleRate = sampleRateOf (edit.engine);
    const auto file = newFile (edit, name);
    t.madeFile (file);
    const auto rendered = renderTracks (t.project, request, file);
    if (! rendered) return rendered.error();

    constexpr float silence = 0.0001f;                  // the engine reports no less than this
    if (rendered->peak <= silence) return Error { "nothing would be heard: '" + name + "' is silent" };

    const auto end = songtime::toTime (edit, request.from) + te::TimeDuration::fromSeconds (rendered->seconds);
    return Sound { file, std::max (request.to - request.from, songtime::toTicks (edit, end) - request.from) };
}

/** Puts a sound where it was recorded. It goes along when the tempo changes, unless it has several. */
Result<te::WaveAudioClip*> place (Transaction& t, te::AudioTrack& track, const Sound& sound, Ticks start, const std::string& name)
{
    audioclips::Reading reading;
    reading.fileTempo = songtime::tempoAt (t.project.edit(), start);
    reading.followsTempo = songtime::hasOneTempo (t.project.edit());
    auto* clip = audioclips::add (t.project, track, sound.file, juce::String::fromUTF8 (name.c_str()), start, sound.length, reading);
    if (clip == nullptr) return Error { "the audio could not be put on the track" };
    t.added ({ Kind::clip, Project::numberOf (clip->state) });
    return clip;
}

ClipRef refOf (const te::Clip& clip)                    { return { Project::numberOf (clip.state) }; }
std::string nameOf (const Project& p, TrackRef track)   { return p.nameOf (track); }

Status set (Transaction& t, Ref ref, std::string_view name, const std::string& value)
{
    const auto property = findProperty (t.project, ref, name);
    return property ? setProperty (t, ref, *property, value) : Status (property.error());
}

/** A track below another one, and as loud as it. */
Result<te::AudioTrack*> trackBelow (Transaction& t, TrackRef source, const std::string& name, bool takesFader)
{
    const auto added = TrackAdd::run (t, { .name = name, .after = source });
    if (! added) return added.error();

    if (takesFader)
        for (auto* property : { "vol", "pan" })
        {
            const auto value = findProperty (t.project, source, property);
            if (! value) return value.error();
            if (auto status = set (t, *added, property, value->get (t.project, source)); ! status) return status.error();
            if (auto* parameter = parameterOf (t.project, source, *value); parameter != nullptr && parameter->hasAutomationPoints())
                t.notice (Ref (source).toString() + "." + property + " is automated; the new track has it as it is without its curve");
        }

    return dynamic_cast<te::AudioTrack*> (t.project.track (added->number));
}

/** Everything about the clip is in the new file, so it plays that from the start. */
Result<ClipRef> flatten (Transaction& t, const clips::Clip& clip)
{
    if (clip.audio == nullptr) return Error { "c" + std::to_string (clip.number) + " has notes, which need the instrument of the track to be heard; leave out effects=off" };
    auto& track = *dynamic_cast<te::AudioTrack*> (clip.audio->getClipTrack());
    const auto name = clips::nameOf (clip);
    const auto sound = render (t, { .tracks = { Project::numberOf (track.state) }, .clips = { clip.number }, .from = clip.start, .to = clip.end(), .tap = Tap::clips, .ringsOut = false }, name);
    if (! sound) return sound.error();
    t.removed ({ Kind::clip, clip.number });
    clips::remove (t.project, clip);
    const auto placed = place (t, track, *sound, clip.start, name);
    if (! placed) return placed.error();
    return refOf (**placed);
}

/** The part of a file that a clip plays, and enough around it to trim the clip later. */
class Piece final : public dsp::Recording
{
public:
    Piece (const te::WaveAudioClip& clip, dsp::Recording& file) : Piece (rangeOf (clip, file), file) {}

    const double from, to;                              // seconds in the file as it is
    const bool isWhole;

    void read (std::int64_t start, int count, float* const* destination) override    { source.read (first + start, count, destination); }

private:
    using Range = std::pair<std::int64_t, std::int64_t>;
    dsp::Recording& source;
    const std::int64_t first;

    Piece (Range range, dsp::Recording& file)
        : Recording (file.channels(), range.second - range.first, file.sampleRate()), from ((double) range.first / file.sampleRate()), to ((double) range.second / file.sampleRate()),
          isWhole (range.first == 0 && range.second == file.frames()), source (file), first (range.first) {}

    static Range rangeOf (const te::WaveAudioClip& clip, const dsp::Recording& file)
    {
        constexpr double margin = 5;
        const double total = audioclips::fileSeconds (clip);
        auto [begin, end] = audioclips::partPlayed (clip);
        if (audioclips::readingOf (clip).reversed) begin = total - std::exchange (end, total - begin);
        const auto frameAt = [&] (double seconds) { return std::clamp<std::int64_t> (std::llround (seconds * file.sampleRate()), 0, file.frames()); };
        return { frameAt (begin - margin), frameAt (end + margin) };
    }
};

/** Copies one part of a split into a file. */
Status write (dsp::Recording& part, const juce::File& destination)
{
    auto file = audio::NewFile::create (destination, part.channels(), part.sampleRate());
    if (! file) return file.error();
    juce::AudioBuffer<float> block (part.channels(), 16384);

    for (std::int64_t at = 0; at < part.frames(); at += block.getNumSamples())
    {
        const auto n = (int) std::min<std::int64_t> (block.getNumSamples(), part.frames() - at);
        part.read (at, n, block.getArrayOfWritePointers());
        if (! (*file)->add (block.getArrayOfReadPointers(), n)) break;
    }

    return (*file)->finish();
}

//==============================================================================
/** What a frozen track goes without: its clips and devices, except for the ones that were off anyway. */
void rest (Transaction& t, te::AudioTrack& track)
{
    auto* undo = &t.project.undo();

    for (auto* clip : track.getClips())
        if (! clip->isMuted())
        {
            clip->state.setProperty (ids::restsFrozen, true, undo);
            clip->state.setProperty (te::IDs::mute, true, undo);
        }

    for (auto* device : t.project.devicesOn ({ Kind::track, Project::numberOf (track.state) }))
        if (device->isEnabled())
        {
            device->state.setProperty (ids::restsFrozen, true, undo);
            device->state.setProperty (te::IDs::enabled, false, undo);
        }
}

bool isFrozen (const te::Track& track)     { return track.state.hasProperty (ids::isFrozen); }

/** Clips of a frozen track are off, and their devices as well. */
Status mustBeAwake (const clips::Clip& clip)
{
    std::vector<const te::Track*> tracks;
    if (clip.audio != nullptr) tracks.push_back (clip.audio->getTrack());
    else for (auto* part : clip.notes.clips) tracks.push_back (part->getTrack());

    for (auto* track : tracks)
        if (track != nullptr && isFrozen (*track)) return Error { Ref { Kind::track, Project::numberOf (track->state) }.toString() + " is frozen; turn frozen off first" };
    return Ok {};
}

Status freeze (Transaction& t, TrackRef ref)
{
    auto* track = dynamic_cast<te::AudioTrack*> (t.project.track (ref.number));
    if (track == nullptr) return Error { Ref (ref).toString() + " is a group; freeze the tracks in it" };

    Ticks from = std::numeric_limits<Ticks>::max(), to = 0;
    for (auto* clip : track->getClips())
        if (! clip->isMuted())
        {
            from = std::min (from, notation::fromBeats (clip->getStartBeat().inBeats()));
            to = std::max (to, notation::fromBeats (clip->getEndBeat().inBeats()));
        }

    if (to <= from) return Error { Ref (ref).toString() + " has no clips that are heard" };
    const auto name = nameOf (t.project, ref) + " frozen";
    const auto sound = render (t, { .tracks = { ref.number }, .from = from, .to = to }, name);
    if (! sound) return sound.error();

    rest (t, *track);
    track->state.setProperty (ids::isFrozen, true, &t.project.undo());
    const auto placed = place (t, *track, *sound, from, name);
    if (! placed) return placed.error();
    (*placed)->state.setProperty (ids::isFreeze, true, &t.project.undo());
    return Ok {};
}

Status unfreeze (Transaction& t, TrackRef ref)
{
    auto* track = dynamic_cast<te::AudioTrack*> (t.project.track (ref.number));
    if (track == nullptr) return Ok {};
    auto* undo = &t.project.undo();
    track->state.removeProperty (ids::isFrozen, undo);

    for (auto* clip : juce::Array<te::Clip*> (track->getClips()))
        if (clip->state.hasProperty (ids::isFreeze))
        {
            t.removed (refOf (*clip));
            clip->removeFromParent();
        }

    for (auto child : track->state)
        if (child.hasProperty (ids::restsFrozen))
        {
            child.removeProperty (ids::restsFrozen, undo);
            if (child.hasType (te::IDs::PLUGIN)) child.setProperty (te::IDs::enabled, true, undo);
            else                                 child.setProperty (te::IDs::mute, false, undo);
        }

    return Ok {};
}

PropertyInfo frozenProperty()
{
    auto property = toggleProperty (Kind::track, "frozen", "On plays the track from one recording of itself, which costs no power; its clips and devices rest until it is off again",
                                    [] (const Project& p, Ref ref) { const auto* track = p.track (ref.number); return track != nullptr && isFrozen (*track); },
                                    [] (Transaction&, Ref, bool) {});

    property.set = [check = property.set] (Transaction& t, Ref ref, const std::string& text) -> Status
    {
        if (auto status = check (t, ref, text); ! status) return status;
        const bool isOn = text == "on" || text == "true";
        const auto* track = t.project.track (ref.number);
        if (track == nullptr || isFrozen (*track) == isOn) return Ok {};
        return isOn ? freeze (t, { ref.number }) : unfreeze (t, { ref.number });
    };

    return property;
}
}

Result<ClipRef> ClipBounce::run (Transaction& t, const Args& a)
{
    std::map<te::AudioTrack*, std::vector<clips::Clip>> byTrack;
    std::set<int> numbers;                              // each once, also if it was named twice

    for (auto ref : a.clips)
    {
        const auto clip = clips::find (t.project, ref.number);
        if (clip.number == 0) return Error { "there is no " + Ref (ref).toString() };
        if (auto status = mustBeAwake (clip); ! status) return status.error();
        if (! numbers.insert (ref.number).second) continue;
        if (clip.audio != nullptr) byTrack[dynamic_cast<te::AudioTrack*> (clip.audio->getClipTrack())].push_back (clip);
        else for (auto* part : clip.notes.clips) byTrack[dynamic_cast<te::AudioTrack*> (part->getClipTrack())].push_back (clip);
    }

    std::optional<ClipRef> first;

    if (! a.effects.value_or (true))
    {
        for (int number : numbers)
        {
            const auto flat = flatten (t, clips::find (t.project, number));
            if (! flat) return flat.error();
            if (! first) first = *flat;
        }

        return *first;
    }

    std::vector<std::pair<te::AudioTrack*, Sound>> sounds;

    // In the order of the track list, so that the result doesn't depend on addresses.
    for (auto* track : t.project.tracks())
    {
        const auto found = byTrack.find (dynamic_cast<te::AudioTrack*> (track));
        if (found == byTrack.end() || found->first == nullptr) continue;

        TrackRenderRequest request { .tracks = { Project::numberOf (track->state) }, .from = std::numeric_limits<Ticks>::max() };
        for (auto& clip : found->second)
        {
            request.clips.push_back (clip.number);
            request.from = std::min (request.from, clip.start);
            request.to = std::max (request.to, clip.end());
        }

        const TrackRef source { request.tracks.front() };
        const auto name = nameOf (t.project, source) + " bounced";
        const auto sound = render (t, request, name);
        if (! sound) return sound.error();
        const auto below = trackBelow (t, source, name, true);
        if (! below) return below.error();
        const auto placed = place (t, **below, *sound, request.from, name);
        if (! placed) return placed.error();
        if (! first) first = refOf (**placed);
    }

    if (! first) return Error { "there is no clip to bounce" };
    for (auto ref : a.clips)
        if (auto status = set (t, ref, "mute", "on"); ! status) return status.error();
    return *first;
}

Result<ClipRef> TrackRender::run (Transaction& t, const Args& a)
{
    TrackRenderRequest request { .tap = Tap::mix };
    std::string names;

    for (auto ref : a.tracks)
    {
        if (t.project.track (ref.number) == nullptr) return Error { "there is no " + Ref (ref).toString() };
        request.tracks.push_back (ref.number);
        names += (names.empty() ? "" : ", ") + nameOf (t.project, ref);
    }

    if (request.tracks.empty()) return Error { "name the tracks to render" };

    if (a.bars)
    {
        const auto bars = t.project.bars();
        request.from = bars.startOf (a.bars->first);
        request.to = bars.startOf (a.bars->end);
        request.ringsOut = false;
    }
    else
    {
        // What a return plays can come from anywhere in the song.
        const bool isReturn = std::ranges::any_of (request.tracks, [&] (int n) { return ! t.project.track (n)->pluginList.getPluginsOfType<te::AuxReturnPlugin>().isEmpty(); });
        request.from = std::numeric_limits<Ticks>::max();
        for (auto* track : t.project.tracks())
            if (isReturn || std::ranges::any_of (request.tracks, [&] (int n) { const auto* wanted = t.project.track (n); return track == wanted || track->isAChildOf (*wanted); }))
                if (auto* audio = dynamic_cast<te::AudioTrack*> (track))
                    for (auto* clip : audio->getClips())
                        if (! clip->isMuted())
                        {
                            request.from = std::min (request.from, notation::fromBeats (clip->getStartBeat().inBeats()));
                            request.to = std::max (request.to, notation::fromBeats (clip->getEndBeat().inBeats()));
                        }
        if (request.to == 0) return Error { "there are no clips that are heard on " + names };
    }

    const auto name = a.name.value_or (names.size() > 40 ? "Render" : names + " render");
    const auto sound = render (t, request, name);
    if (! sound) return sound.error();
    const auto track = TrackAdd::run (t, { .name = name });
    if (! track) return track.error();
    const auto placed = place (t, *dynamic_cast<te::AudioTrack*> (t.project.track (track->number)), *sound, request.from, name);
    if (! placed) return placed.error();
    return refOf (**placed);
}

Result<Ok> AudioSplit::run (Transaction& t, const Args& a)
{
    const auto clip = clips::find (t.project, a.clip.number);
    if (clip.number == 0) return Error { "there is no " + Ref (a.clip).toString() };
    if (clip.audio == nullptr) return Error { Ref (a.clip).toString() + " has notes; only audio clips can be split" };
    if (auto status = mustBeAwake (clip); ! status) return status.error();
    if (a.into != "hits" && a.into != "center") return Error { "into is hits or center" };

    const auto recording = audio::FileRecording::open (audioclips::fileOf (*clip.audio));
    if (! recording) return recording.error();
    const bool isCenter = a.into == "center";
    if (isCenter && (*recording)->channels() < 2) return Error { "its file has one channel, so everything is in the center" };

    // Not all of a long file for a bar of it.
    Piece piece (*clip.audio, **recording);
    std::unique_ptr<dsp::SpectralSplitter> splitter;
    if (isCenter) splitter = std::make_unique<dsp::CenterSplitter> (piece); else splitter = std::make_unique<dsp::PartSplitter> (piece);

    const TrackRef source { Project::numberOf (clip.audio->getClipTrack()->state) };
    const auto name = clips::nameOf (clip);
    TrackRef below = source;

    for (const bool isFirst : { true, false })
    {
        const auto partName = name + (isCenter ? isFirst ? " center" : " sides" : isFirst ? " tones" : " hits");
        const auto file = t.project.isCopyForChecking() ? audioclips::fileOf (*clip.audio) : newFile (t.project.edit(), partName);
        if (! t.project.isCopyForChecking())
        {
            t.madeFile (file);
            if (auto status = write (isFirst ? splitter->first() : splitter->rest(), file); ! status) return status.error();
        }

        // The second goes below the first, which has the fader of the source already.
        const auto track = trackBelow (t, below, partName, true);
        if (! track) return track.error();
        below = { Project::numberOf ((*track)->state) };

        // The same clip with another file, so that it can still be moved and stretched as before.
        const auto copied = clips::copy (t.project, clip, clip.start);
        if (! copied) return Error { "the parts could not be put on tracks" };
        auto* part = clips::find (t.project, copied->number).audio;
        clips::moveToTrack (t.project, *part, **track);
        part = clips::find (t.project, copied->number).audio;
        if (piece.isWhole) audioclips::setFile (t.project, *part, file);
        else audioclips::setPiece (t.project, *part, file, piece.from, piece.to);
        part->setName (juce::String::fromUTF8 (partName.c_str()));
        t.added (*copied);
    }

    if (! clip.mute)
        if (auto status = set (t, a.clip, "mute", "on"); ! status) return status.error();

    return Ok {};
}

void addRenderCommands (Registry& r)
{
    r.add<AudioSplit>();
    r.add<ClipBounce>();
    r.add<TrackRender>();
    r.add (frozenProperty());
}
}
