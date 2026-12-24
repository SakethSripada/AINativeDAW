#include "Review.h"
#include "ai/ScriptParts.h"
#include "engine/EngineHost.h"
#include "engine/ProjectFile.h"
#include "ui/review/ChangeText.h"
#include "ui/support/TimeText.h"

namespace daw::ui
{
namespace
{
constexpr double settlingSeconds = 0.25;        // copying a large project takes a while, so not after every edit
}

Review::Review (Workspace& w, ai::Proposals& p) : workspace (w), proposals (p)
{
    proposals.addListener (this);
    workspace.session.addListener (this);
    workspace.clock.add (*this);
    proposalsChanged();
}

Review::~Review()
{
    stopListening();
    workspace.clock.remove (*this);
    workspace.session.removeListener (this);
    proposals.removeListener (this);
}

void Review::setOpen (bool shouldBeOpen)
{
    if (std::exchange (isOpen, shouldBeOpen) == shouldBeOpen) return;
    update();
}

//==============================================================================
int Review::position() const
{
    const auto open = proposals.open();
    const auto place = std::find_if (open.begin(), open.end(), [&] (auto& p) { return p.number == shownNumber; });
    return (int) (place - open.begin());
}

void Review::showNext (int by)
{
    const auto open = proposals.open();
    if (open.size() < 2) return;
    const int count = (int) open.size();
    shownNumber = open[(std::size_t) ((position() + by + count) % count)].number;
    unticked.clear();
    stopListening();
    update();
}

void Review::proposalsChanged()
{
    if (const auto* p = shown(); p == nullptr || p->state != ai::Proposal::State::open)
    {
        const auto open = proposals.open();
        shownNumber = open.empty() ? 0 : open.front().number;
        unticked.clear();
        stopListening();
        return update();                // what was marked is decided, so it can't wait
    }

    later();
    changed();
}

void Review::projectChanged (const commands::Step&)
{
    isSoundDue = true;
    later();
    changed();              // the list of what agents did
}

void Review::later()
{
    isDue = true;
    dueAt = now + settlingSeconds;
}

void Review::frame (double seconds)
{
    now = seconds;
    if (isDue && isOpen && seconds >= dueAt && ! workspace.session.isInGesture()) update();
    if (comparison != nullptr) comparison->update();
}

//==============================================================================
std::optional<std::set<std::string>> Review::chosenParts() const
{
    if (unticked.empty()) return {};
    std::set<std::string> parts;
    if (const auto* p = shown()) for (auto& part : p->parts) if (unticked.count (part) == 0) parts.insert (part);
    return parts;
}

int Review::chosenCount() const     { return (int) std::count_if (rowList.begin(), rowList.end(), [] (auto& r) { return r.isChosen; }); }

bool Review::isOutOfDate() const
{
    return std::any_of (rowList.begin(), rowList.end(), [] (auto& r) { return r.isChosen && r.conflict.isNotEmpty(); });
}

void Review::setChosen (const std::string& part, bool shouldChoose)
{
    const auto* p = shown();
    if (p == nullptr) return;
    const auto statements = script::parse (p->script);
    if (! statements) return;

    if (shouldChoose)
    {
        if (const auto needed = ai::withNeededParts (*statements, { part })) for (auto& n : *needed) unticked.erase (n);
    }
    else
    {
        for (auto& other : p->parts)
            if (const auto needed = ai::withNeededParts (*statements, { other }); needed && needed->count (part) != 0) unticked.insert (other);
    }

    isSoundDue = true;
    update();
}

//==============================================================================
Result<std::vector<commands::Change>> Review::run (commands::Session& session, const ai::Proposal& p, const std::optional<std::set<std::string>>& parts) const
{
    if (parts && parts->empty()) return std::vector<commands::Change>();
    auto options = proposals.optionsFor (p.label, p.author);
    if (parts) options.groups = *parts;
    const auto done = session.run (p.script, options);
    if (! done) return done.error();
    return done->changes;
}

/** A copy that never plays, with these parts in it. */
Result<Review::Copy> Review::tryOut (const ai::Proposal& p, const std::optional<std::set<std::string>>& parts) const
{
    Copy copy;
    copy.session = std::make_unique<commands::Session> (workspace.session.project().createCopyForChecking());
    const auto done = run (*copy.session, p, parts);
    if (! done) return done.error();
    copy.changes = *done;
    copy.scene = std::make_unique<Scene> (copy.session->project());
    return copy;
}

void Review::update()
{
    isDue = false;
    rowList.clear();
    problemText.clear();
    Marks marks;

    if (const auto* p = shown(); p != nullptr && isOpen)
    {
        if (const auto proposed = tryOut (*p, std::nullopt); ! proposed)
        {
            problemText = toJuce (proposed.error().message);
            stopListening();
        }
        else
        {
            makeRows (*p, *proposed);
            const auto chosen = unticked.empty() ? Result<Copy> (Copy()) : tryOut (*p, chosenParts());
            marks = Marks::between (workspace.scene, *proposed->scene, chosen && chosen->scene != nullptr ? *chosen->scene : *proposed->scene);
        }
    }
    else
    {
        stopListening();
    }

    if (comparison != nullptr && std::exchange (isSoundDue, false))
    {
        const bool wasListening = isListeningToProposed();
        stopListening();
        if (const auto ready = prepareSound(); ! ready) workspace.report (ready.error()); else listenToProposed (wasListening);
    }

    workspace.setMarks (std::move (marks));
    changed();
}

void Review::makeRows (const ai::Proposal& p, const Copy& proposed)
{
    const auto& scene = *proposed.scene;
    const ChangeText text (workspace.session.project(), proposed.session->project(), workspace.scene, scene);

    // The parts of the script, or else the tracks that it touches.
    std::vector<std::pair<std::string, std::vector<commands::Change>>> groups;
    const auto groupFor = [&] (const std::string& key) -> auto&
    {
        for (auto& g : groups) if (g.first == key) return g.second;
        return groups.emplace_back (key, std::vector<commands::Change>()).second;
    };

    for (auto& part : p.parts) groupFor (part);
    for (auto& c : proposed.changes) groupFor (p.parts.empty() ? std::to_string (text.trackOf (c)) : c.part).push_back (c);

    for (auto& [key, changes] : groups)
    {
        if (changes.empty() && p.parts.empty()) continue;
        Row row;
        for (auto& c : changes) if (row.track == 0) row.track = text.trackOf (c);

        const auto* track = scene.track (row.track);
        if (track == nullptr) track = workspace.scene.track (row.track);
        row.trackName = track != nullptr ? track->name : juce::String ("Song");
        row.color = track != nullptr ? track->color : color::text3;

        auto phrases = text.describe (changes);
        if (phrases.isEmpty()) phrases.add ("Changes nothing");

        if (! p.parts.empty())
        {
            row.part = key;
            row.isChosen = unticked.count (key) == 0;
            if (! key.empty()) row.title = toJuce (key);
            if (const auto conflict = proposals.conflictIn (p, key)) row.conflict = toJuce (*conflict);
        }
        else if (const auto conflict = proposals.conflictIn (p))
        {
            row.conflict = toJuce (*conflict);
        }

        if (row.title.isEmpty()) { row.title = phrases[0]; phrases.remove (0); }
        if (phrases.size() > 3) { const int more = phrases.size() - 3; phrases.removeRange (3, more); phrases.add ("and " + juce::String (more) + " more"); }
        row.detail = phrases.joinIntoString (", ");

        const auto extendTo = [&] (const ClipItem* c)
        {
            if (c == nullptr) return;
            if (workspace.scene.clip (c->number) != nullptr && row.clip == 0) row.clip = c->number;
            row.range = row.range ? TimeRange { std::min (row.range->start, c->start), std::max (row.range->end, c->end()) } : TimeRange { c->start, c->end() };
        };

        for (auto& c : changes)
        {
            if (c.object.kind == Kind::clip) { extendTo (workspace.scene.clip (c.object.number)); extendTo (scene.clip (c.object.number)); }
            if (c.object.kind == Kind::pattern) for (auto& clip : scene.clipList()) if (clip.pattern == c.object.number) extendTo (&clip);
        }

        rowList.push_back (std::move (row));
    }

    const auto placeOf = [&] (int track)
    {
        const auto& tracks = scene.trackList();
        return std::find_if (tracks.begin(), tracks.end(), [=] (auto& t) { return t.number == track; }) - tracks.begin();
    };
    std::stable_sort (rowList.begin(), rowList.end(), [&] (auto& a, auto& b) { return placeOf (a.track) < placeOf (b.track); });
}

//==============================================================================
void Review::go (const Row& row)
{
    const auto* clip = workspace.scene.clip (row.clip);
    if (clip != nullptr)                                        workspace.selection.selectClip (clip->number, clip->owner, clip->pattern);
    else if (workspace.scene.track (row.track) != nullptr)      workspace.selectTrack (row.track);

    if (! row.range) return;
    workspace.transport.setLoopRange ({ row.range->start, row.range->end });
    workspace.transport.setLooping (true);
    if (workspace.onReveal) workspace.onReveal (*row.range);
}

void Review::accept()
{
    const auto* p = shown();
    if (p == nullptr || chosenCount() == 0) return;
    stopListening();
    if (const auto done = proposals.accept (shownNumber, chosenParts().value_or (std::set<std::string>())); ! done) workspace.report (done.error());
}

void Review::reject()
{
    if (const auto done = proposals.reject (shownNumber); ! done) workspace.report (done.error());
}

void Review::renew()
{
    if (const auto done = proposals.renew (shownNumber); ! done) workspace.report (done.error());
    update();
}

//==============================================================================
/** Opens a second copy of the project that plays, with the ticked parts in it. This takes as long
    as opening the project. */
Status Review::prepareSound()
{
    const auto* p = shown();
    if (p == nullptr) return Error { "there is no proposal to hear" };
    auto& project = workspace.session.project();
    auto copy = openProject (project.edit().engine, projectfile::capture (project).state);
    if (copy == nullptr) return Error { "the project could not be copied for listening" };
    auto session = std::make_unique<commands::Session> (std::move (copy));
    if (const auto done = run (*session, *p, chosenParts()); ! done) return done.error();

    auto created = Comparison::create (workspace.transport, project, session->project());
    if (! created) return created.error();
    alternative = std::move (session);
    comparison = std::move (*created);
    comparison->setMatchesLoudness (shouldMatchLoudness);
    return Ok {};
}

void Review::listenToProposed (bool shouldListen)
{
    if (shouldListen && comparison == nullptr)
    {
        isSoundDue = false;
        if (const auto ready = prepareSound(); ! ready) workspace.report (ready.error());
    }

    if (comparison != nullptr) comparison->listenToAlternative (shouldListen);
    workspace.levels.setSource (isListeningToProposed() ? comparison->alternativeTransport() : workspace.transport);
    changed();
}

void Review::stopListening()
{
    workspace.levels.setSource (workspace.transport);
    comparison.reset();
    alternative.reset();
}

void Review::setMatchesLoudness (bool shouldMatch)
{
    shouldMatchLoudness = shouldMatch;
    if (comparison != nullptr) comparison->setMatchesLoudness (shouldMatch);
    changed();
}

//==============================================================================
namespace
{
/** Steps are in the order of their revisions. */
const commands::Step* stepAt (const std::vector<commands::Step>& steps, int revision)
{
    for (auto& s : steps) if (s.revision == revision) return &s;
    return nullptr;
}

/** A change from the log with the name of its object in place of the ref, if it is still there. */
juce::String withName (const Project& project, const juce::String& change)
{
    if (change.startsWith ("+ ") || change.startsWith ("- "))
        return change.substring (2).fromFirstOccurrenceOf (" ", false, false).unquoted() + (change[0] == '+' ? " added" : " removed");

    const auto end = change.indexOfChar ('.');
    const auto ref = end > 0 ? Ref::parse (change.substring (0, end).toStdString()) : std::nullopt;
    if (! ref || ! project.exists (*ref)) return change;
    const auto name = toJuce (project.nameOf (*ref));
    return name.isEmpty() ? change : name + ": " + change.substring (end + 1);
}
}

std::vector<Review::PastStep> Review::history (bool isOnlyAgents) const
{
    std::map<int, int> undos, redos;
    const auto& done = workspace.session.undoableSteps();
    const auto& undone = workspace.session.redoableSteps();
    for (std::size_t i = 0; i < done.size(); ++i)   undos[done[i].revision] = (int) (done.size() - i);
    for (std::size_t i = 0; i < undone.size(); ++i) redos[undone[i].revision] = (int) (undone.size() - i);

    std::vector<PastStep> steps;
    const auto& entries = workspace.session.log().entries();

    for (auto e = entries.rbegin(); e != entries.rend(); ++e)
    {
        if (e->isReversal || (isOnlyAgents && e->author == "user")) continue;
        const auto undo = undos.find (e->revision), redo = redos.find (e->revision);
        steps.push_back ({ e->number, toJuce (e->label), e->author == "user" ? juce::String ("You") : toJuce (e->author), e->time, e->isUndone,
                           e->revision != 0 && undo != undos.end() ? undo->second : 0, e->revision != 0 && redo != redos.end() ? redo->second : 0 });
    }

    return steps;
}

juce::StringArray Review::describe (const PastStep& past) const
{
    const auto& session = workspace.session;
    const auto* entry = session.log().find (past.number);
    if (entry == nullptr) return {};

    const auto* step = entry->revision == 0 ? nullptr : stepAt (session.undoableSteps(), entry->revision);
    if (step == nullptr && entry->revision != 0) step = stepAt (session.redoableSteps(), entry->revision);
    if (step != nullptr)
    {
        const ChangeText text (session.project(), session.project(), workspace.scene, workspace.scene);
        std::vector<std::pair<int, std::vector<commands::Change>>> byTrack;

        for (auto& change : step->changes)
        {
            const int track = text.trackOf (change);
            auto known = std::find_if (byTrack.begin(), byTrack.end(), [&] (auto& t) { return t.first == track; });
            if (known == byTrack.end()) known = byTrack.insert (byTrack.end(), { track, {} });
            known->second.push_back (change);
        }

        juce::StringArray lines;

        for (auto& [track, changes] : byTrack)
        {
            const auto* named = workspace.scene.track (track);
            const auto phrases = text.describe (changes).joinIntoString (", ");
            if (phrases.isNotEmpty()) lines.add ((named != nullptr ? named->name + ": " : juce::String()) + phrases);
        }

        return lines;
    }

    // The details of older steps are gone, but the log keeps their text.
    juce::StringArray lines;
    for (auto& change : entry->changes) lines.add (withName (session.project(), toJuce (change)));
    if (entry->moreChanges > 0) lines.add ("and " + juce::String (entry->moreChanges) + " more");
    return lines;
}

juce::String Review::scriptOf (const PastStep& past) const
{
    const auto* entry = workspace.session.log().find (past.number);
    return entry != nullptr ? toJuce (entry->script) : juce::String();
}

void Review::undoOrRedo (const PastStep& step)
{
    // The list was made before a change that is still waiting became a step.
    const auto before = (int) workspace.session.undoableSteps().size();
    workspace.session.finishChanges();
    const int undos = step.undos > 0 ? step.undos + (int) workspace.session.undoableSteps().size() - before : 0;

    for (int i = 0; i < std::max (undos, step.redos); ++i)
        if (const auto done = step.undos > 0 ? workspace.session.undo() : workspace.session.redo(); ! done) return workspace.report (done.error());
}
}
