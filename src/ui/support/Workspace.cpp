#include "Workspace.h"
#include "commands/RenderJobs.h"
#include "commands/PluginCommands.h"
#include "plugins/PluginLibrary.h"
#include "ui/support/NoteEdits.h"

namespace daw::ui
{
juce::String toJuce (std::string_view s)        { return juce::String (juce::CharPointer_UTF8 (s.data()), s.size()); }

juce::String capitalized (std::string_view s)
{
    const auto text = toJuce (s);
    return text.substring (0, 1).toUpperCase() + text.substring (1);
}

Workspace::Workspace (commands::Session& s, Transport& t, FrameClock& c)
    : session (s), transport (t), clock (c), levels (t), scene (s.project())
{
    session.addListener (this);
    selection.patternFor = [this] (int track, const std::vector<int>& clips, int pattern) { return follow (track, clips, pattern); };
    selection.addListener (this);
    plugins::PluginLibrary::of (session.project().edit().engine).addChangeListener (this);
    clock.add (levels);
    transport.onJump = [this] (Ticks t) { reveal ({ .range = TimeRange { t, t } }); };
    recording.onProblem = [this] (const Error& e) { report (e); };
    recording.onRecorded = [this] (int clip) { if (const auto* c = scene.clip (clip)) open ({ .view = viewFor (c->owner), .clip = clip }); };
    recording.onChange = [this] { listeners.call ([] (Listener& l) { l.recordingChanged(); }); };
    session.renderJobs().onOver = [this] (const std::string& label, const auto& outcome)
    {
        if (! outcome) report (outcome.error());
        else if (onDone) onDone (toJuce (label) + " is done");
    };
    knobs.onProblem = [this] (const Error& e) { report (e); };
    knobs.onConnected = [this] (juce::String text) { if (onDone) onDone (std::move (text)); };
    library::Catalog::get().setPlugins (commands::pluginSounds (session.project().edit().engine));
    if (! scene.trackList().empty()) selectTrack (scene.trackList().front().number);
}

Workspace::~Workspace()
{
    transport.onJump = nullptr;
    session.renderJobs().onOver = nullptr;
    clock.remove (levels);
    plugins::PluginLibrary::of (session.project().edit().engine).removeChangeListener (this);
    selection.removeListener (this);
    session.removeListener (this);
}

void Workspace::projectChanged (const commands::Step& step)
{
    // Not for undo and redo, which make a revision but no step of their own.
    const auto before = std::exchange (placeBeforeDrag, {}).value_or (Place { shown, selection.clips() });
    if (const auto& steps = session.undoableSteps(); ! steps.empty() && steps.back().revision == step.revision) placesBefore[step.revision] = before;
    if (constexpr std::size_t most = 1000; placesBefore.size() > most) placesBefore.erase (placesBefore.begin());

    apply (step.changes);
    transport.refreshLoop();
}

void Workspace::projectPreviewed (const std::vector<commands::Change>& changes)
{
    if (! placeBeforeDrag) placeBeforeDrag = Place { shown, selection.clips() };
    apply (changes);
    if (! session.isInGesture()) placeBeforeDrag.reset();           // it was canceled
}

void Workspace::changeListenerCallback (juce::ChangeBroadcaster*)
{
    const auto& library = plugins::PluginLibrary::of (session.project().edit().engine);
    const bool hasFinished = std::exchange (wasLookingForPlugins, library.isScanning()) && ! wasLookingForPlugins;
    if (! library.isScanning()) library::Catalog::get().setPlugins (commands::pluginSounds (session.project().edit().engine));
    listeners.call ([] (Listener& l) { l.pluginsChanged(); });
    if (library.isScanning()) return;
    apply ({ { commands::Change::Type::changed, { Kind::device, 0 }, "place" } });
    if (! hasFinished) return;

    const auto& found = library.lastResult();
    if (! found.blocked.isEmpty())
        report (Error { (found.added.isEmpty() ? std::string() : "Found " + std::to_string (found.added.size()) + (found.added.size() == 1 ? " plugin. " : " plugins. "))
                         + (found.blocked.size() == 1 ? "The plugin " + found.blocked[0].toStdString() + " doesn't work" : std::to_string (found.blocked.size()) + " plugins don't work")
                         + " and won't be used: see Folders and blocked plugins in the library" });
    else if (! found.added.isEmpty() && onDone)
        onDone (found.added.size() == 1 ? "Found the plugin " + found.added[0] : "Found " + juce::String (found.added.size()) + " plugins");
}

void Workspace::apply (const std::vector<commands::Change>& changes)
{
    const int parts = scene.update (changes);
    if (parts == 0) return;

    show (targetNow (parts));
    selection.prune (shown.pattern, [&] (int n) { return n == masterChannel || scene.track (n) != nullptr; },
                     [&] (int n) { return scene.clip (n) != nullptr; },
                     [&] (int n) { return scene.device (n) != nullptr; });
    if (selection.track() == 0 && ! scene.trackList().empty() && ! session.isInGesture()) selectTrack (scene.trackList().front().number);
    if ((parts & Scene::tracks) != 0) recording.updateTracks();
    listeners.call ([=] (Listener& l) { l.sceneChanged (parts); });
    announce();
}

void Workspace::setTool (Tool t)
{
    if (std::exchange (currentTool, t) != t) listeners.call ([] (Listener& l) { l.toolChanged(); });
}

void Workspace::setWritesAutomation (bool shouldWrite)
{
    if (std::exchange (isWriting, shouldWrite) != shouldWrite) listeners.call ([] (Listener& l) { l.toolChanged(); });
}

void Workspace::touch (const std::vector<commands::Session::PropertyValue>& values)
{
    if (! values.empty() && AutomationWriter::canWrite (session.project(), { values.front() })) touched = AutomationKey { values.front().object, values.front().property };
}

void Workspace::setMarks (Marks m)
{
    currentMarks = std::move (m);
    listeners.call ([] (Listener& l) { l.marksChanged(); });
}

void Workspace::render (const juce::String& label, const juce::String& script)
{
    commands::Session::ScriptOptions options;
    options.label = label.toStdString();
    if (const auto status = session.renderJobs().start (script.toStdString(), options, [w = juce::WeakReference<Workspace> (this)] (auto& done)
        {
            // Selected, but what is worked on by then stays in front.
            if (w != nullptr && done) w->openAdded (done->changes, false);
        }); ! status) report (status.error());
}

//==============================================================================
void Workspace::report (const Error& e)
{
    if (! onProblem) return;
    auto text = toJuce (e.message);
    onProblem (text.substring (0, 1).toUpperCase() + text.substring (1));
}

juce::String Workspace::labelFor (std::string_view command)
{
    const auto id = toJuce (command);
    juce::String verb;
    for (const auto c : id.fromFirstOccurrenceOf (".", false, false))
    {
        if (juce::CharacterFunctions::isUpperCase (c)) verb << ' ';
        verb << juce::String::charToString (juce::CharacterFunctions::toLowerCase (c));
    }
    return verb.substring (0, 1).toUpperCase() + verb.substring (1) + " " + id.upToFirstOccurrenceOf (".", false, false);
}

void Workspace::setProperty (Ref ref, std::string_view name, const juce::String& value)
{
    touch ({ { ref, std::string (name), {} } });
    if (const auto status = session.setProperty (ref, name, value.toStdString()); ! status) report (status.error());
}

std::optional<commands::Session::Outcome> Workspace::run (const juce::String& label, const juce::String& script)
{
    commands::Session::ScriptOptions options;
    options.label = label.toStdString();
    auto outcome = session.run (script.toStdString(), options);
    if (outcome) return *outcome;
    report (outcome.error());
    return {};
}

//==============================================================================
void Workspace::undo()
{
    const auto step = session.undoableSteps().empty() ? commands::Step() : session.undoableSteps().back();
    if (const auto done = session.undo(); ! done) return report (done.error());
    if (const auto place = placesBefore.find (step.revision); place != placesBefore.end()) goBackTo (place->second);
    revealChanged (step.changes, false);
}

void Workspace::redo()
{
    const auto step = session.redoableSteps().empty() ? commands::Step() : session.redoableSteps().back();
    if (const auto done = session.redo(); ! done) return report (done.error());
    revealChanged (step.changes, true);
}

void Workspace::goBackTo (const Place& place)
{
    const auto& t = place.target;
    const bool isThere = t.added ? scene.track (t.added->track) != nullptr : t.clip != 0 ? scene.clip (t.clip) != nullptr : scene.pattern (t.pattern) != nullptr;

    if (t != shown)
    {
        if (scene.track (t.track) != nullptr) selection.setTrack (t.track);
        if (isThere)
        {
            show (t);
            selection.setPattern (t.pattern);
            announce();
        }
    }

    const bool wereThere = std::all_of (place.clips.begin(), place.clips.end(), [&] (int c) { return scene.clip (c) != nullptr; });
    if (wereThere && place.clips != selection.clips() && selection.notes().empty()) selection.setClips (place.clips);
}

void Workspace::revealChanged (const std::vector<commands::Change>& changes, bool shouldSelect)
{
    for (auto& c : changes)
    {
        const int number = c.object.number;
        const auto* clip = c.object.kind == Kind::clip ? scene.clip (number) : c.object.kind == Kind::pattern && shown.pattern == number ? scene.clip (shown.clip) : nullptr;
        const auto* pattern = c.object.kind == Kind::pattern ? scene.pattern (number) : nullptr;
        const int track = clip != nullptr ? clip->owner : pattern != nullptr ? pattern->owner : c.object.kind == Kind::track ? number : c.object.kind == Kind::device ? scene.channelOf (number) : 0;
        if (scene.track (track) == nullptr) continue;

        if (shouldSelect && track != shown.track && (pattern == nullptr || ! playsTrack (*pattern, shown.track))) selectTrack (track);
        return reveal ({ .track = track, .range = clip != nullptr ? std::optional (TimeRange { clip->start, clip->end() }) : std::nullopt });
    }
}

//==============================================================================
bool Workspace::playsTrack (const PatternItem& p, int track) const
{
    return p.owner == track || std::find (p.channels.begin(), p.channels.end(), track) != p.channels.end();
}

int Workspace::currentLane() const
{
    const auto* p = scene.pattern (selection.pattern());
    if (p == nullptr || p->channels.empty()) return 0;
    if (std::find (p->channels.begin(), p->channels.end(), selection.track()) != p->channels.end()) return selection.track();

    for (int channel : p->channels)
        if (const auto lane = p->notes.find (channel); lane != p->notes.end() && steps::isMelodic (lane->second)) return channel;
    return p->channels.front();
}

void Workspace::open (const Destination& d, bool toFront)
{
    if (const auto* c = scene.clip (d.clip)) selection.selectClip (c->number, d.track != 0 ? d.track : c->owner, c->pattern);
    else if (d.track != 0 && d.track != selection.track())
    {
        selection.setClips ({});            // what was chosen on another track isn't what one looks at now
        selectTrack (d.track);
    }
    if (scene.pattern (d.pattern) != nullptr) selection.setPattern (d.pattern);
    if (scene.device (d.device) != nullptr) selection.setDevice (d.device);
    if (onGo) onGo (d, toFront);
}

namespace
{
/** The number of the first thing of a kind that was added and that is meant, or 0. */
template <class IsMeant>
int firstAddedOf (const std::vector<commands::Change>& changes, Kind kind, IsMeant&& isMeant)
{
    for (auto& c : changes)
        if (c.type == commands::Change::Type::added && c.object.kind == kind && isMeant (c.object.number)) return c.object.number;
    return 0;
}
}

std::optional<Destination> Workspace::placeOfAdded (const std::vector<commands::Change>& changes) const
{
    const auto firstAdded = [&] (Kind kind, auto&& isMeant) { return firstAddedOf (changes, kind, isMeant); };

    // A group that comes with its tracks is one thing.
    const auto isAdded = [&] (int track) { return track != 0 && firstAdded (Kind::track, [=] (int n) { return n == track; }) != 0; };
    const int track = firstAdded (Kind::track, [&] (int n) { const auto* t = scene.track (n); return t != nullptr && ! isAdded (t->parent); });
    const auto* clip = scene.clip (firstAdded (Kind::clip, [&] (int n) { const auto* c = scene.clip (n); return c != nullptr && (track == 0 || c->owner == track); }));

    if (track == 0 && clip == nullptr) return {};
    const int owner = track != 0 ? track : clip->owner;
    return Destination { .view = viewFor (owner), .track = owner, .clip = clip != nullptr ? clip->number : 0 };
}

void Workspace::openAdded (const std::vector<commands::Change>& changes, bool toFront)
{
    if (const auto place = placeOfAdded (changes)) return open (*place, toFront);
    const auto firstAdded = [&] (Kind kind, auto&& isMeant) { return firstAddedOf (changes, kind, isMeant); };

    const int instrument = firstAdded (Kind::device, [&] (int n) { const auto* d = scene.device (n); return d != nullptr && d->isInstrument; });
    if (instrument != 0)
    {
        const int owner = scene.channelOf (instrument);
        const bool isInPlace = std::any_of (changes.begin(), changes.end(), [] (auto& c) { return c.type == commands::Change::Type::removed && c.object.kind == Kind::device; });
        if (! isInPlace) return open ({ .view = viewFor (owner), .track = owner, .device = instrument }, toFront);

        // Another sound for what is there already is judged where one is, and the hits or notes stay.
        if (selection.track() != owner) selectTrack (owner);
        selection.setDevice (instrument);
        return reveal ({ .track = owner });
    }

    if (const int effect = firstAdded (Kind::device, [&] (int n) { return scene.device (n) != nullptr; })) open ({ .view = View::sound, .track = scene.channelOf (effect), .device = effect }, toFront);
}

std::optional<Ticks> Workspace::positionInPattern (int number) const
{
    const auto* pattern = scene.pattern (number);
    const auto now = transport.position();
    const auto* clip = pattern != nullptr ? scene.clipAt (number, now) : nullptr;
    if (clip == nullptr || pattern->length <= 0) return {};
    return (now - clip->start + clip->offset) % pattern->length;
}

std::optional<Ticks> Workspace::playedPosition (int number) const
{
    return transport.isPlaying() ? positionInPattern (number) : std::nullopt;
}

//==============================================================================
void Workspace::loopCurrentClip()
{
    if (shown.clip > 0) transport.setLoopedClip (shown.clip);
    else report ({ "choose a clip to loop first" });
}

void Workspace::selectionChanged()
{
    if (! session.isInGesture()) placeBeforeDrag.reset();      // of a drag that ended where it began
    announce();
    if (transport.loopMode() == LoopMode::clip && shown.clip > 0 && shown.clip != transport.loopedClip()) transport.setLoopedClip (shown.clip, Transport::When::afterRound);
}

void Workspace::showWhenStopped (const AutomationKey& key)      { if (std::ranges::find (newCurves, key) == newCurves.end()) newCurves.push_back (key); }

void Workspace::showWritten()
{
    if (newCurves.empty() || transport.isPlaying()) return;
    for (const auto& key : std::exchange (newCurves, {})) if (onShowAutomation && scene.curve (key) != nullptr) onShowAutomation (key);
}

//==============================================================================
Status ProjectDrag::update (const std::vector<commands::Session::PropertyValue>& values)
{
    auto& session = workspace.session;
    workspace.touch (values);
    if (! writer && workspace.writesAutomation() && workspace.transport.isPlaying() && AutomationWriter::canWrite (session.project(), values)) writer.emplace (session.project(), AutomationWriter::Playhead::of (workspace.transport));
    if (! writer) return session.updateGesture (values);
    writer->write (values);
    return session.updateGestureWith ([this] (commands::Transaction& t) { return writer->draw (t, false); });
}

void ProjectDrag::commit()
{
    if (! std::exchange (isOpen, false)) return;

    if (writer)
    {
        for (const auto& key : writer->keys()) workspace.showWhenStopped (key);
        writer->finish();
        if (const auto done = workspace.session.updateGestureWith ([this] (commands::Transaction& t) { return writer->draw (t, true); }); ! done) workspace.report (done.error());
    }

    workspace.session.commitGesture();
}
}
