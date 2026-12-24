#include "Workspace.h"
#include "commands/PluginCommands.h"
#include "ui/support/NoteEdits.h"

namespace daw::ui
{
juce::String toJuce (std::string_view s)        { return juce::String (juce::CharPointer_UTF8 (s.data()), s.size()); }

Workspace::Workspace (commands::Session& s, Transport& t, FrameClock& c)
    : session (s), transport (t), clock (c), levels (t), scene (s.project())
{
    session.addListener (this);
    selection.addListener (this);
    clock.add (levels);
    transport.onJump = [this] (Ticks t) { reveal ({ .range = TimeRange { t, t } }); };
    recording.onProblem = [this] (const Error& e) { report (e); };
    recording.onChange = [this] { listeners.call ([] (Listener& l) { l.recordingChanged(); }); };
    library::Catalog::get().setPlugins (commands::pluginSounds (session.project().edit().engine));
    if (! scene.trackList().empty()) selectTrack (scene.trackList().front().number);
}

Workspace::~Workspace()
{
    transport.onJump = nullptr;
    clock.remove (levels);
    selection.removeListener (this);
    session.removeListener (this);
}

void Workspace::projectChanged (const commands::Step& step)
{
    apply (step.changes);
    transport.refreshLoop();
}

void Workspace::projectPreviewed (const std::vector<commands::Change>& changes)     { apply (changes); }

void Workspace::apply (const std::vector<commands::Change>& changes)
{
    const int parts = scene.update (changes);
    if (parts == 0) return;

    selection.prune ([&] (int n) { return n == masterChannel || scene.track (n) != nullptr; },
                     [&] (int n) { return scene.pattern (n) != nullptr; },
                     [&] (int n) { return scene.clip (n) != nullptr; },
                     [&] (int n) { return scene.device (n) != nullptr; });
    if (selection.track() == 0 && ! scene.trackList().empty() && ! session.isInGesture()) selectTrack (scene.trackList().front().number);
    if ((parts & Scene::tracks) != 0) recording.updateTracks();
    listeners.call ([=] (Listener& l) { l.sceneChanged (parts); });
}

void Workspace::setTool (Tool t)
{
    if (std::exchange (currentTool, t) != t) listeners.call ([] (Listener& l) { l.toolChanged(); });
}

void Workspace::setMarks (Marks m)
{
    currentMarks = std::move (m);
    listeners.call ([] (Listener& l) { l.marksChanged(); });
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

int Workspace::patternFor (int track) const
{
    if (const auto* current = scene.pattern (selection.pattern()); current != nullptr && playsTrack (*current, track)) return current->number;

    const auto now = transport.position();
    int found = 0;

    for (auto& c : scene.clipList())
        if (const auto* p = scene.pattern (c.pattern); p != nullptr && playsTrack (*p, track))
        {
            if (found == 0 || c.start <= now) found = p->number;
            if (c.start > now) break;
        }

    if (found == 0)
        for (auto& p : scene.patternList())
            if (playsTrack (p, track)) { found = p.number; break; }

    return found;
}

void Workspace::selectTrack (int number)
{
    // The master plays no pattern of its own, so the editors stay on the one they show.
    const int pattern = number == masterChannel ? selection.pattern() : patternFor (number);
    selection.setTrack (number);
    selection.setPattern (pattern);
}

void Workspace::open (const Destination& d)
{
    if (const auto* c = scene.clip (d.clip)) selection.selectClip (c->number, d.track != 0 ? d.track : c->owner, c->pattern);
    else if (d.track != 0 && d.track != selection.track()) selectTrack (d.track);
    if (scene.pattern (d.pattern) != nullptr) selection.setPattern (d.pattern);
    if (scene.device (d.device) != nullptr) selection.setDevice (d.device);
    if (onGo) onGo (d, true);
}

std::optional<Ticks> Workspace::positionInPattern (int number) const
{
    if (! transport.isPlaying()) return {};
    const auto* pattern = scene.pattern (number);
    const auto now = transport.position();
    const auto* clip = pattern != nullptr ? scene.clipAt (number, now) : nullptr;
    if (clip == nullptr || pattern->length <= 0) return {};
    return (now - clip->start + clip->offset) % pattern->length;
}

//==============================================================================
int Workspace::currentClip() const
{
    if (selection.clips().size() == 1) return selection.clips().front();
    const ClipItem* found = nullptr;

    for (auto& c : scene.clipList())
        if (c.pattern != 0 && c.pattern == selection.pattern())
        {
            if (found == nullptr || c.start <= transport.position()) found = &c;
            if (selection.hasClip (c.number)) return c.number;
        }

    return found != nullptr ? found->number : 0;
}

void Workspace::loopCurrentClip()
{
    if (const int clip = currentClip()) transport.setLoopedClip (clip);
    else report ({ "choose a clip to loop first" });
}

void Workspace::selectionChanged()
{
    if (transport.loopMode() != LoopMode::clip) return;
    if (const int clip = currentClip(); clip != 0 && clip != transport.loopedClip()) transport.setLoopedClip (clip, Transport::When::afterRound);
}
}
