#include "Scene.h"
#include "commands/ChannelUtility.h"
#include "commands/Properties.h"
#include "commands/TrackSound.h"
#include "devices/DevicePlugin.h"
#include "model/ClipTakes.h"
#include "model/Clips.h"
#include "model/Patterns.h"
#include "model/Sections.h"
#include "ui/support/Selection.h"
#include "ui/theme/TrackColors.h"
#include <set>

namespace daw::ui
{
Scene::Scene (const Project& p) : project (p)       { reload(); }

void Scene::reload()
{
    readSong();
    readTracks();
    readDevices();
    readDrums (true);
    readPatterns();
    readClips();
    readSections();
    readAutomation();
    readSilence();
}

int Scene::update (const std::vector<commands::Change>& changes)
{
    using Type = commands::Change::Type;
    int parts = 0;
    bool allPatterns = false, allClips = false;
    std::set<int> movedClips, otherClips, editedPatterns, otherPatterns;       // the others came or went
    std::vector<AutomationKey> editedCurves;

    for (auto& c : changes)
    {
        const bool isValue = c.type == Type::changed;

        if (isValue && c.property.ends_with (commands::automationSuffix))
        {
            editedCurves.push_back ({ c.object, c.property.substr (0, c.property.size() - commands::automationSuffix.size()) });
            continue;
        }

        switch (c.object.kind)
        {
            case Kind::track:
                if (isValue && (c.property == "vol" || c.property == "pan" || c.property == "width")) { parts |= mixer; break; }
                parts |= tracks | mixer;
                if (! isValue || c.property == "place" || c.property == "group") allPatterns = allClips = true;
                if (! isValue) parts |= devices;
                break;

            case Kind::pattern:
                (isValue ? editedPatterns : otherPatterns).insert (c.object.number);
                break;

            case Kind::clip:
                (isValue && c.property != "pattern" && c.property != "track" ? movedClips : otherClips).insert (c.object.number);

                // Its notes went to the other track with it.
                if (isValue && c.property == "track")
                    if (const auto now = daw::clips::find (project, c.object.number); now.number != 0 && now.audio == nullptr)
                        for (int number : daw::takes::patternsOf (project, now)) editedPatterns.insert (number);
                break;

            case Kind::song:    parts |= song; break;
            case Kind::master:  parts |= mixer; break;
            case Kind::section: parts |= sections; break;

            // A fader that is down can be heard as soon as something moves it.
            case Kind::modulator:
                parts |= modulation;
                if (! isValue || c.property == "routes" || c.property.ends_with (".vol")) parts |= mixer;
                break;

            // Controls read the parameters they show; only what the lists say is kept here.
            case Kind::device:
                if (! isValue || c.property == "width" || c.property == "place" || c.property == "preset" || c.property == "active" || isSend (c.object.number)) parts |= mixer;
                if (! isValue || c.property == "place" || c.property == "active" || c.property == "preset" || c.property == "sidechain") parts |= devices;
                break;
        }
    }

    // The lanes that have notes and the faders that are up.
    const auto whatPlays = [&]
    {
        std::vector<int> playing;
        for (int number : editedPatterns) if (const auto* p = pattern (number)) for (auto& [channel, notes] : p->notes) if (! notes.empty()) playing.push_back (channel);
        if (parts & mixer) for (auto& t : trackItems) if (! t.isDown) playing.push_back (-t.number);
        return playing;
    };

    const auto before = whatPlays();
    if (parts & song) { readSong(); allClips = true; }
    if (parts & (tracks | mixer)) readTracks();
    if (parts & devices) readDevices();
    if ((parts & (tracks | devices)) != 0 || allPatterns) readDrums (allPatterns);

    if (allPatterns)
    {
        readPatterns();
        allClips = true;        // a clip's row is that of its pattern's owner
    }
    else
    {
        if (! otherPatterns.empty()) readPatterns (otherPatterns);
        for (int number : editedPatterns)
            if (const auto place = patternPlaces.find (number); place != patternPlaces.end())
                readPattern (patternItems[place->second], daw::patterns::find (project, number));
    }

    // A section takes the points in it along, and points stay in their bars when the tempo changes.
    if (parts & (tracks | devices | sections | song)) { readAutomation(); parts |= automation; }
    else if (! editedCurves.empty()) { readAutomation (editedCurves); parts |= automation; }

    const bool hasOtherClips = allClips || ! otherClips.empty();
    movedClips.insert (otherClips.begin(), otherClips.end());
    if (allClips) readClips();
    else if (! movedClips.empty() || ! otherPatterns.empty()) readClips ({ movedClips.begin(), movedClips.end() });

    if (allPatterns || ! editedPatterns.empty() || ! otherPatterns.empty()) parts |= patterns;
    if (allClips || ! movedClips.empty()) parts |= clips;

    // It looks at every device, so not for each step of dragging notes, clips or a fader.
    if ((parts & (tracks | devices)) || allPatterns || hasOtherClips || before != whatPlays()) if (readSilence()) parts |= tracks;

    // The last section ends with the last clip.
    if ((parts & sections) || ((parts & clips) && ! sectionItems.empty())) readSections();
    return parts;
}

//==============================================================================
void Scene::readSong()
{
    barMap = project.bars();
    ticksPerBar = barMap.changes().front().meter.bar();
    tempoList = daw::songtime::temposOf (project.edit());
    songMeter = barMap.changes().front().meter.toString();
    songKey = project.edit().state.getChildWithName (ids::project)["key"].toString();
}

bool Scene::isSend (int number) const
{
    return std::any_of (trackItems.begin(), trackItems.end(), [&] (auto& t) { return std::any_of (t.sends.begin(), t.sends.end(), [&] (auto& s) { return s.number == number; }); });
}

void Scene::readSections()
{
    sectionItems.clear();
    for (auto& s : daw::sections::all (project, length())) 
    {
        const auto color = s.color.empty() ? defaultTrackColor (s.number) : juce::Colour (0xff000000u | (juce::uint32) juce::String (s.color).getHexValue32());
        sectionItems.push_back ({ s.number, juce::String::fromUTF8 (s.name.c_str()), s.start, s.end, color });
    }
}

void Scene::readAutomation()
{
    automationItems.clear();
    const auto add = [&] (int channel) { for (auto& item : ui::readAutomation (project, channel)) automationItems.push_back (std::move (item)); };
    for (auto& t : trackItems) add (t.number);
    add (masterChannel);
}

/** Only these, which is quick enough for every step of a drag. */
void Scene::readAutomation (const std::vector<AutomationKey>& keys)
{
    for (auto& key : keys)
    {
        const auto known = std::find_if (automationItems.begin(), automationItems.end(), [&] (auto& item) { return item.key == key; });
        const auto property = project.exists (key.ref) ? commands::findProperty (project, key.ref, key.property) : Error {};
        auto* parameter = property ? commands::parameterOf (project, key.ref, *property) : nullptr;
        const bool hasPoints = parameter != nullptr && parameter->hasAutomationPoints();

        // The first or last point of a curve adds or removes an item.
        if (known == automationItems.end() || ! hasPoints) return readAutomation();
        known->points = commands::automationPoints (project, *parameter);
    }
}

const AutomationItem* Scene::curve (const AutomationKey& key) const
{
    const auto found = std::find_if (automationItems.begin(), automationItems.end(), [&] (auto& item) { return item.key == key; });
    return found != automationItems.end() ? &*found : nullptr;
}

bool Scene::isAutomated (int channel) const
{
    return std::any_of (automationItems.begin(), automationItems.end(), [=] (auto& item) { return item.channel == channel; });
}

void Scene::readTracks()
{
    std::set<int> receiving;
    trackItems.clear();
    trackPlaces.clear();
    if (auto* v = project.volumeOf ({ Kind::master, 0 })) masterLevel = Project::levelOf (*v);

    for (auto* t : project.tracks())
    {
        TrackItem item;
        item.number = Project::numberOf (t->state);
        item.name = t->getName();
        item.isGroup = Project::isGroup (*t);
        item.mute = t->state[te::IDs::mute];
        item.solo = t->state[te::IDs::solo];
        item.isSoloSafe = t->state[te::IDs::soloIsolate];
        item.root = Project::rootPitch (*t);
        if (const auto sound = commands::soundOf (project, *t); sound && ! item.isGroup) item.soundKind = sound->kind;

        auto* audio = dynamic_cast<te::AudioTrack*> (t);
        auto* folder = dynamic_cast<te::FolderTrack*> (t);

        auto* fader = audio != nullptr ? audio->getVolumePlugin() : folder != nullptr ? folder->getVolumePlugin() : nullptr;

        if (auto* v = fader)
        {
            item.volume = Project::levelOf (*v);
            item.isDown = commands::isDown (*v);
            item.pan = Project::panOf (*v) * 100.0;
            item.width = commands::utilityValue (project, { Kind::track, item.number }, commands::UtilitySetting::width);
        }


        const auto plugins = t->pluginList.getPlugins();
        const int faderPlace = plugins.indexOf (fader);

        for (auto* send : project.sendsOn ({ Kind::track, item.number }))
        {
            const int target = Project::targetOf (*send);
            item.sends.push_back ({ Project::numberOf (send->state), target, te::volumeFaderPositionToDB (send->gain->getCurrentExplicitValue()),
                                    plugins.indexOf (send) < faderPlace, send->isEnabled() });
            receiving.insert (target);
        }

        if (auto* parent = t->getParentTrack())
            if (const auto place = trackPlaces.find (Project::numberOf (parent->state)); place != trackPlaces.end())
            {
                auto& p = trackItems[place->second];
                item.parent = p.number;
                item.depth = p.depth + 1;
                ++p.children;
            }

        // Tracks without a color of their own take their group's.
        const auto own = t->getColour();
        item.color = ! own.isTransparent() ? own : item.parent != 0 ? trackItems[trackPlaces[item.parent]].color : defaultTrackColor (item.number);

        trackPlaces[item.number] = trackItems.size();
        trackItems.push_back (std::move (item));
    }

    for (auto& t : trackItems) t.isDrums = drumTracks.contains (t.number);

    receiverList.clear();
    for (auto& t : trackItems) if (receiving.count (t.number) > 0) receiverList.push_back (t.number);

    const auto silenced = commands::silencedBySolo (project);
    for (auto& t : trackItems) t.isSilenced = silenced.count (t.number) > 0;
}

/** Returns whether anything differs. */
bool Scene::readSilence()
{
    std::map<int, commands::Content> content;
    for (auto& c : clipItems) if (c.audio) content[c.owner].audio = true;
    for (auto& p : patternItems)
        if (p.uses > 0) for (auto& [channel, notes] : p.notes) if (! notes.empty()) content[channel].notes = true;

    auto now = commands::silentTracks (project, content);
    return std::exchange (silent, now) != now;
}

/** Looks through the notes that samplers play, so only once there are other tracks or instruments. */
void Scene::readDrums (bool isForced)
{
    std::vector<int> instruments;
    for (auto& t : trackItems)
    {
        instruments.insert (instruments.end(), { -t.number, t.parent });
        for (auto& d : devicesOn (t.number)) if (d.isInstrument) instruments.push_back (d.number);
    }

    if (std::exchange (drumsReadFrom, instruments) == instruments && ! isForced) return;
    for (auto& t : trackItems)
    {
        const auto* track = project.track (t.number);
        t.isDrums = t.isGroup ? t.children > 0 : track != nullptr && commands::kindOf (project, *track) == commands::TrackKind::drums;
    }

    // From the last up, so that the groups in a group are known before it.
    for (auto t = trackItems.rbegin(); t != trackItems.rend(); ++t)
        if (t->parent != 0 && ! t->isDrums) trackItems[trackPlaces[t->parent]].isDrums = false;
    drumTracks.clear();
    for (auto& t : trackItems) if (t.isDrums) drumTracks.insert (t.number);
}

void Scene::readDevices()
{
    deviceItems.clear();

    const auto read = [&] (Ref channel, int number)
    {
        for (auto* plugin : project.devicesOn (channel))
        {
            auto* external = dynamic_cast<te::ExternalPlugin*> (plugin);
            const auto* device = dynamic_cast<const devices::DevicePlugin*> (plugin);
            const auto* bypass = device != nullptr ? device->bypassParameter() : nullptr;

            DeviceItem item;
            item.number = Project::numberOf (plugin->state);
            item.type = device != nullptr && device->type() != nullptr ? std::string (device->type()->id) : std::string();
            item.name = plugin->getName();
            item.isInstrument = plugin->isSynth();
            item.isActive = bypass != nullptr ? bypass->getCurrentExplicitValue() < 0.5f : plugin->isEnabled();
            item.isBroken = external != nullptr && external->getAudioPluginInstance() == nullptr;
            item.hasWindow = ! item.isBroken && (external == nullptr || external->getAudioPluginInstance()->hasEditor());
            item.canListen = plugin->canSidechain();
            if (const auto source = plugin->getSidechainSourceID(); source.isValid())
                if (const auto* track = te::findTrackForID (plugin->edit, source)) item.listensTo = Project::numberOf (track->state);
            item.showsReduction = device != nullptr && device->showsReduction();
            deviceItems[number].push_back (std::move (item));
        }
    };

    read ({ Kind::master }, masterChannel);
    for (auto& t : trackItems) read ({ Kind::track, t.number }, t.number);
}

void Scene::readPatterns()
{
    patternItems.clear();
    patternPlaces.clear();

    for (const auto& tree : daw::patterns::all (project))
    {
        PatternItem item;
        readPattern (item, tree);
        patternPlaces[item.number] = patternItems.size();
        patternItems.push_back (std::move (item));
    }
}

/** Those that came or went, which leaves the others as they are. */
void Scene::readPatterns (const std::set<int>& numbers)
{
    std::erase_if (patternItems, [&] (auto& p) { return numbers.count (p.number) > 0; });

    // In the order of the project, so that each finds the ones before it in their places.
    std::size_t place = 0;
    for (const auto& tree : daw::patterns::all (project))
    {
        if (numbers.count (Project::numberOf (tree)) > 0) readPattern (*patternItems.emplace (patternItems.begin() + (std::ptrdiff_t) place), tree);
        ++place;
    }

    patternPlaces.clear();
    for (std::size_t i = 0; i < patternItems.size(); ++i) patternPlaces[patternItems[i].number] = i;
}

void Scene::readPattern (PatternItem& item, const juce::ValueTree& tree)
{
    if (! tree.isValid()) return;
    item.number = Project::numberOf (tree);
    item.name = tree[ids::name].toString();
    item.length = (juce::int64) tree[ids::length];
    item.notes = daw::patterns::notesIn (project, tree);
    item.edition = ++editions;

    const auto* owner = daw::patterns::ownerOf (project, tree);
    item.owner = owner != nullptr ? Project::numberOf (owner->state) : 0;

    item.channels.clear();
    for (auto& lane : daw::patterns::lanesOf (project, tree)) item.channels.push_back (lane.channel);
}

namespace
{
AudioItem toAudio (const te::WaveAudioClip& clip)
{
    const auto reading = daw::audioclips::readingOf (clip);
    const double tempo = clip.edit.tempoSequence.getBpmAt (clip.getPosition().getStart());
    const auto toTicks = [&] (te::TimeDuration d) { return notation::fromBeats (d.inSeconds() * tempo / 60.0); };

    AudioItem item;
    item.file = daw::audioclips::fileOf (clip);
    item.name = clip.getName();
    item.offset = reading.offset;
    item.total = daw::audioclips::fileSeconds (clip);
    const auto start = notation::fromBeats (clip.getStartBeat().inBeats()), end = notation::fromBeats (clip.getEndBeat().inBeats());
    item.lines = daw::audioclips::timingOf (clip).lines (start, end);
    item.loops = reading.loops;
    item.reversed = reading.reversed;
    item.gain = juce::Decibels::decibelsToGain (clip.getGainDB());
    item.fadeIn = toTicks (clip.getFadeIn());
    item.fadeOut = toTicks (clip.getFadeOut());
    item.fadeInCurve = clip.getFadeInType();
    item.fadeOutCurve = clip.getFadeOutType();
    return item;
}

ClipItem toItem (const Project& project, const Scene& scene, const daw::clips::Clip& c)
{
    const auto take = daw::takes::choiceOf (project, c);

    if (c.audio != nullptr)
    {
        const auto* track = c.audio->getTrack();
        return { c.number, 0, track != nullptr ? Project::numberOf (track->state) : 0, c.start, c.length, 0, c.mute, take, daw::takes::windowOf (c), toAudio (*c.audio) };
    }

    const int pattern = Project::numberOf (c.notes.pattern);
    const auto* item = scene.pattern (pattern);
    return { c.number, pattern, item != nullptr ? item->owner : 0, c.start, c.length, c.notes.offset, c.mute, take, daw::takes::windowOf (c), {} };
}
}

void Scene::readClips()
{
    clipItems.clear();
    for (auto& c : daw::clips::all (project)) clipItems.push_back (toItem (project, *this, c));
    for (auto& c : clipItems) c.edition = ++editions;
    indexClips();
}

void Scene::readClips (const std::vector<int>& numbers)
{
    std::set<int> gone (numbers.begin(), numbers.end());

    for (auto& c : daw::clips::find (project, numbers))
    {
        if (c.number == 0) continue;
        gone.erase (c.number);
        const auto place = clipPlaces.find (c.number);
        auto& item = place != clipPlaces.end() ? clipItems[place->second] : clipItems.emplace_back();
        item = toItem (project, *this, c);
        item.edition = ++editions;
    }

    if (! gone.empty()) std::erase_if (clipItems, [&] (auto& c) { return gone.count (c.number) > 0; });
    // Only their keys are sorted, because the clips themselves are large.
    struct Key { Ticks start; int number; std::size_t place; auto operator<=> (const Key&) const = default; };
    std::vector<Key> keys;
    keys.reserve (clipItems.size());
    for (std::size_t i = 0; i < clipItems.size(); ++i) keys.push_back ({ clipItems[i].start, clipItems[i].number, i });

    if (! std::is_sorted (keys.begin(), keys.end()))
    {
        // A drag moves a few of thousands, so each is only taken back to its place.
        for (auto k = std::next (keys.begin()); k != keys.end(); ++k)
            if (*k < *std::prev (k)) std::rotate (std::upper_bound (keys.begin(), k, *k), k, std::next (k));

        std::vector<ClipItem> sorted;
        sorted.reserve (keys.size());
        for (auto& key : keys) sorted.push_back (std::move (clipItems[key.place]));
        clipItems = std::move (sorted);
    }

    indexClips();
}

void Scene::indexClips()
{
    songEnd = 0;
    for (auto& c : clipItems) songEnd = std::max (songEnd, c.end());
    for (auto& p : patternItems) p.uses = 0;

    for (std::size_t i = 0; i < clipItems.size(); ++i)
    {
        clipPlaces[clipItems[i].number] = i;
        if (const auto p = patternPlaces.find (clipItems[i].pattern); p != patternPlaces.end()) ++patternItems[p->second].uses;
    }

    // Those that are gone. Making all of it anew would take longer than the rest of a step of a drag.
    if (clipPlaces.size() > clipItems.size())
        std::erase_if (clipPlaces, [this] (auto& p) { return p.second >= clipItems.size() || clipItems[p.second].number != p.first; });
}

//==============================================================================
const TrackItem* Scene::track (int number) const
{
    const auto place = trackPlaces.find (number);
    return place != trackPlaces.end() ? &trackItems[place->second] : nullptr;
}

bool Scene::isHeard (int number) const
{
    const auto* t = track (number);
    if (t != nullptr && t->isSilenced) return false;
    for (; t != nullptr; t = track (t->parent)) if (t->mute) return false;
    return true;
}

const std::vector<DeviceItem>& Scene::devicesOn (int track) const
{
    static const std::vector<DeviceItem> none;
    const auto found = deviceItems.find (track);
    return found != deviceItems.end() ? found->second : none;
}

const DeviceItem* Scene::device (int number) const
{
    for (auto& [track, list] : deviceItems)
        for (auto& d : list)
            if (d.number == number) return &d;

    return nullptr;
}

int Scene::channelOf (int number) const
{
    for (auto& [track, list] : deviceItems)
        for (auto& d : list)
            if (d.number == number) return track;

    return 0;
}

const PatternItem* Scene::pattern (int number) const
{
    if (number == newNumber) return added ? &added->second : nullptr;
    const auto place = patternPlaces.find (number);
    return place != patternPlaces.end() ? &patternItems[place->second] : nullptr;
}

const ClipItem* Scene::clip (int number) const
{
    if (number == newNumber) return added ? &added->first : nullptr;
    const auto place = clipPlaces.find (number);
    return place != clipPlaces.end() ? &clipItems[place->second] : nullptr;
}

const SectionItem* Scene::section (int number) const
{
    const auto found = std::find_if (sectionItems.begin(), sectionItems.end(), [&] (auto& s) { return s.number == number; });
    return found != sectionItems.end() ? &*found : nullptr;
}

const ClipItem* Scene::clipAt (int patternNumber, Ticks t) const
{
    if (const auto* c = clip (newNumber); patternNumber == newNumber) return c != nullptr && c->start <= t && t < c->end() ? c : nullptr;

    for (auto& c : clipItems)
        if (c.pattern == patternNumber && c.start <= t && t < c.end())
            return &c;

    return nullptr;
}

notation::BarMap Scene::barsIn (int pattern) const
{
    const auto* first = pattern == newNumber ? clip (newNumber) : nullptr;
    if (first == nullptr && pattern != 0)
        if (const auto found = std::ranges::find (clipItems, pattern, &ClipItem::pattern); found != clipItems.end()) first = &*found;       // they are by start
    return notation::BarMap ({ { 1, barMap.at (first != nullptr ? first->start : 0).meter } });
}
}
