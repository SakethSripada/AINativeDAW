#include "PickerGoal.h"
#include "library/SoundKinds.h"
#include "notation/Time.h"
#include "ui/library/Scripts.h"

namespace daw::ui
{
using Role = LibraryItem::Role;

PickerGoal::PickerGoal (const Workspace& w, const PickerRequest& r) : workspace (w), request (r), drums (r.what == What::drum ? r.track : placing::drumsFor (w))
{
    if (const auto* d = w.scene.device (r.afterDevice); r.what == What::changeSound && d != nullptr && ! d->isInstrument) device = d->type;
}

juce::String PickerGoal::nameOf (int track) const
{
    const auto* t = workspace.scene.track (track);
    return t != nullptr ? t->name : juce::String ("Master");
}

juce::String PickerGoal::title() const
{
    if (! device.empty()) return "Presets of " + workspace.scene.device (request.afterDevice)->name;

    switch (request.what)
    {
        case What::sound:       return "Add a sound";
        case What::effect:      return "Add an effect to " + nameOf (request.track);
        case What::input:       return "Record a voice or instrument";
        case What::drum:        return request.drum ? "Change " + nameOf (request.drum->track) : juce::String ("Add a drum");
        case What::changeSound: break;
    }

    return placing::kindOf (workspace, request.track) == commands::TrackKind::empty ? "Choose a sound for " + nameOf (request.track) : "Change the sound of " + nameOf (request.track);
}

std::string PickerGoal::current() const
{
    if (! isChange() || ! device.empty()) return {};
    const auto& project = workspace.session.project();
    const auto* t = project.track (changedTrack());
    const auto sound = t != nullptr ? commands::soundOf (project, *t) : std::nullopt;
    return sound ? sound->id : std::string();
}

int PickerGoal::deviceToSave() const
{
    if (! isChange()) return 0;
    for (auto& d : workspace.scene.devicesOn (changedTrack()))
        if (request.afterDevice != 0 ? d.number == request.afterDevice : d.isInstrument) return d.type.empty() || d.isBroken ? 0 : d.number;
    return 0;
}

SoundRows::Query PickerGoal::start (const std::string& lastPlace) const
{
    SoundRows::Query q;
    q.takesEffects = isForEffects();
    q.takesSounds = ! q.takesEffects;
    if (isForEffects())
    {
        q.page = SoundRows::Page::effects;
        q.device = device;
        return q;
    }

    if (const auto sound = library::Catalog::get().find (current())) q.place = sound->kind;
    else if (request.what == What::drum) q.place = "drums";
    else
    {
        std::set<std::string> kinds;
        const auto& project = workspace.session.project();
        for (auto& t : workspace.scene.trackList())
        {
            const auto* track = project.track (t.number);
            if (track == nullptr) continue;
            if (const auto known = commands::soundOf (project, *track)) kinds.insert (known->kind);
            if (commands::kindOf (project, *track) == commands::TrackKind::drums) kinds.insert ("drums");
        }

        q.place = missingKind (kinds);
        if (q.place.empty()) q.place = lastPlace.empty() ? std::string ("synth") : lastPlace;
    }

    return q;
}

//==============================================================================
std::vector<PickerGoal::Choice> PickerGoal::targetsFor (const LibraryItem& item) const
{
    if (isChange() || request.what == What::effect || request.what == What::input)
        return { { Target::track, nameOf (request.what == What::effect ? request.track : changedTrack()) } };

    std::vector<Choice> choices { { Target::newTrack, "A new track" } };
    if (item.role() == Role::drum && drums != 0) choices.insert (choices.begin(), { Target::drums, "Into " + nameOf (drums) });

    // An empty track waits for something to play.
    if (const int t = workspace.selection.track(); t > 0 && item.role() != Role::effect && placing::kindOf (workspace, t) == commands::TrackKind::empty && ! workspace.scene.track (t)->isGroup)
        choices.push_back ({ Target::track, nameOf (t) });
    return choices;
}

juce::String PickerGoal::verbFor (Target target) const
{
    if (isChange()) return "Use";
    return target == Target::drums ? "Add to " + nameOf (drums) : juce::String ("Add");
}

bool PickerGoal::canHavePhrase (const LibraryItem& item, Target target) const
{
    return target == Target::newTrack && request.what == What::sound && item.kind == LibraryItem::Kind::catalog && item.entry.canHear && item.role() != Role::effect;
}

placing::Plan PickerGoal::planFor (const LibraryItem& item, Target target, const commands::PhraseFit* phrase) const
{
    using Place = placing::Place;
    const auto done = [&] (const juce::String& label, const juce::String& script) { return placing::Plan { label, label, script, placing::Plan::Shape::row }; };

    // Among the effects of a track, plugins that play notes are not meant.
    if (request.what == What::effect)
        return done ("Add " + item.name, scripts::addEffect (item, request.track, request.afterDevice != 0 ? std::optional (request.afterDevice) : std::nullopt));

    if (isChange())
    {
        if (request.afterDevice != 0)
            if (const auto script = scripts::intoDevice (workspace, item, request.afterDevice))
                return done (device.empty() ? "Change " + nameOf (request.track) + " to " + item.name : "Load " + item.name, *script);

        // A key of a kit can't change alone, so a drum of its own takes over beside it.
        const int track = changedTrack();
        if (request.drum && request.drum->pitch) return placing::plan (workspace, { item }, { Place::Where::steps, track, -1, 0, 0, request.track });
        if (item.role() == Role::loop || item.role() == Role::effect || item.role() == Role::notes) return placing::plan (workspace, { item }, { Place::Where::header, track });
        const bool isNew = placing::kindOf (workspace, track) == commands::TrackKind::empty;
        return done ((isNew ? "Add " + item.name : "Change " + nameOf (track) + " to " + item.name), scripts::use (workspace, item, track));
    }

    if (target == Target::drums) return placing::plan (workspace, { item }, { Place::Where::steps, 0, -1, 0, 0, drums });
    if (target == Target::track) return placing::plan (workspace, { item }, { Place::Where::header, workspace.selection.track() });

    // A new track, wherever that is: single drums don't join the ones beside them then.
    int above = request.track;
    while (const auto* t = workspace.scene.track (above)) { if (t->parent == 0 || placing::kindOf (workspace, t->parent) != commands::TrackKind::drums) break; above = t->parent; }
    auto plan = placing::plan (workspace, { item }, { Place::Where::below, above });
    if (phrase != nullptr && canHavePhrase (item, target)) plan.script << phraseClip (item, *phrase);
    return plan;
}

/** The example that was just heard. It starts with the section at the playhead, or with the eight bars there, and
    ends with the song if it is within it. In a song that is shorter than the example, all of it is there once. */
juce::String PickerGoal::phraseClip (const LibraryItem& item, const commands::PhraseFit& fit) const
{
    const auto preset = library::Catalog::get().presetOf (item.entry.id);
    if (! preset) return {};

    const auto& scene = workspace.scene;
    const auto now = workspace.transport.position(), bar = scene.bar(), whole = 8 * bar;
    Ticks start = now - now % whole, end = start + whole;
    for (auto& s : scene.sectionList()) if (s.start <= now && now < s.end) { start = s.start; end = std::min (s.end, start + whole); }

    const auto phrase = commands::phraseFor (*preset, fit);
    double last = 0;
    for (auto& n : phrase.notes) last = std::max (last, (double) n.start);
    const auto beats = last * fit.tempo / 60.0;
    const auto bars = std::max<Ticks> (1, notation::fromBeats (beats) / bar + 1);
    const auto loop = bars * bar;
    if (const auto length = scene.length(); start < length) end = std::min (end, std::max (length, start + loop));
    return "clip1 = clip.add(track1, at=" + toJuce (notation::printPosition (scene.bars().toPosition (start))) + ", len=" + toJuce (notation::printTicks (end - start))
            + ", loop=" + toJuce (notation::printTicks (loop)) + ", notes=" + scripts::quoted (toJuce (commands::textOf (phrase, fit, bar))) + ")\n";
}
}
