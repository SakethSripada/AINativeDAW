#include "TrackActions.h"
#include "commands/Properties.h"
#include "commands/RenderCommands.h"
#include "commands/SoloCommands.h"
#include "commands/TrackCommands.h"
#include <algorithm>

namespace daw::ui::trackactions
{
namespace
{
/** Without leaving the view that it was done in. */
void show (Workspace& w, int track)
{
    w.selectTrack (track);
    w.reveal ({ .track = track });
}

std::vector<TrackRef> refsOf (const std::vector<int>& tracks)
{
    std::vector<TrackRef> refs;
    for (int n : tracks) refs.push_back ({ n });
    return refs;
}

juce::String listOf (const std::vector<int>& tracks)
{
    juce::StringArray names;
    for (int n : tracks) names.add ("t" + juce::String (n));
    return "[" + names.joinIntoString (", ") + "]";
}

juce::String plural (const char* verb, std::size_t count)       { return juce::String (verb) + (count == 1 ? " track" : " tracks"); }
}

std::vector<int> chosen (const Workspace& w, int track)
{
    if (! w.selection.hasTrack (track)) return { track };
    std::vector<int> list;
    for (auto& t : w.scene.trackList()) if (w.selection.hasTrack (t.number)) list.push_back (t.number);
    return list;
}

std::vector<int> outermost (const Scene& scene, const std::vector<int>& tracks)
{
    std::vector<int> list;

    for (int n : tracks)
    {
        const auto* t = scene.track (n);
        while (t != nullptr && t->parent != 0 && std::find (tracks.begin(), tracks.end(), t->parent) == tracks.end()) t = scene.track (t->parent);
        if (t != nullptr && t->parent == 0) list.push_back (n);
    }

    return list;
}

bool areAll (const Scene& scene, const std::vector<int>& tracks, bool TrackItem::* property)
{
    return std::all_of (tracks.begin(), tracks.end(), [&] (int n) { const auto* t = scene.track (n); return t != nullptr && t->*property; });
}

void set (Workspace& w, const std::vector<int>& tracks, const char* property, const juce::String& value, const juce::String& label)
{
    juce::String script;
    for (int n : tracks) script << "t" << n << "." << property << " = " << value << "\n";
    if (script.isNotEmpty()) w.run (label, script);
}

void toggleMute (Workspace& w, const std::vector<int>& tracks)
{
    const bool isOn = areAll (w.scene, tracks, &TrackItem::mute);
    set (w, tracks, "mute", isOn ? "off" : "on", plural (isOn ? "Unmute" : "Mute", tracks.size()));
}

void toggleSolo (Workspace& w, const std::vector<int>& tracks)
{
    const bool isOn = areAll (w.scene, tracks, &TrackItem::solo);
    set (w, tracks, "solo", isOn ? "off" : "on", plural (isOn ? "Unsolo" : "Solo", tracks.size()));
}

void group (Workspace& w, const std::vector<int>& tracks)
{
    const auto list = outermost (w.scene, tracks);
    if (list.empty()) return;               // gone while a menu was open

    // A track without a color of its own takes that of its group, but these are known by the ones they have.
    juce::String script;
    for (int n : list) script << "t" << n << ".color = '#" << w.scene.track (n)->color.toDisplayString (false) << "'\n";
    script << "made = track.group('Group', " << listOf (list) << ")\n";
    if (const auto done = w.run (plural ("Group", tracks.size()), script))
    {
        const int made = done->bindings.at ("made").number;
        show (w, made);
        if (w.onNameTrack) w.onNameTrack (made);
    }
}

void ungroup (Workspace& w, const std::vector<int>& tracks)
{
    std::vector<int> groups;
    for (int n : tracks) if (const auto* t = w.scene.track (n); t != nullptr && t->isGroup) groups.push_back (n);
    if (! groups.empty()) w.perform<commands::TrackUngroup> ({ refsOf (groups) }, "Ungroup");
}

void duplicate (Workspace& w, const std::vector<int>& tracks)
{
    juce::String script;
    const auto list = outermost (w.scene, tracks);
    if (list.empty()) return;
    for (int n : list) script << "copy" << n << "x = track.copy(t" << n << ")\n";

    // Together behind the last one, as they stand. Those of different groups stay in theirs.
    const bool areTogether = std::all_of (list.begin(), list.end(), [&] (int n) { return w.scene.track (n)->parent == w.scene.track (list.front())->parent; });
    if (list.size() > 1 && areTogether)
    {
        juce::StringArray names;
        for (int n : list) names.add ("copy" + juce::String (n) + "x");
        script << "track.move([" << names.joinIntoString (", ") << "], after=t" << list.back() << ")\n";
    }

    const auto done = w.run (plural ("Duplicate", list.size()), script);
    if (! done) return;
    std::vector<int> copies;
    for (int n : list) copies.push_back (done->bindings.at ("copy" + std::to_string (n) + "x").number);
    show (w, copies.front());
    w.selection.setTracks (copies, copies.front());
}

void remove (Workspace& w, const std::vector<int>& tracks)
{
    const auto list = outermost (w.scene, tracks);
    w.perform<commands::TrackDelete> ({ refsOf (list) }, plural ("Delete", list.size()));
}

bool canFreeze (const Scene& scene, const std::vector<int>& tracks)
{
    return std::none_of (tracks.begin(), tracks.end(), [&] (int n) { const auto* t = scene.track (n); return t == nullptr || t->isGroup; });
}

bool areFrozen (const Workspace& w, const std::vector<int>& tracks)
{
    const auto& project = w.session.project();
    return std::all_of (tracks.begin(), tracks.end(), [&] (int n)
    {
        const auto frozen = commands::findProperty (project, trackRef (n), "frozen");
        return frozen && frozen->get (project, trackRef (n)) == "on";
    });
}

void toggleFreeze (Workspace& w, const std::vector<int>& tracks)
{
    const bool isOn = areFrozen (w, tracks);
    if (isOn) return set (w, tracks, "frozen", "off", plural ("Unfreeze", tracks.size()));

    // What plays has to be recorded first.
    juce::String script;
    for (int n : tracks) script << toJuce (trackRef (n).toString()) << ".frozen = on\n";
    w.render (plural ("Freeze", tracks.size()), script);
}

void render (Workspace& w, const std::vector<int>& tracks)
{
    w.render (plural ("Render", tracks.size()), "track.render(" + listOf (outermost (w.scene, tracks)) + ")");
}

void isolate (Workspace& w, const std::vector<int>& tracks)     { w.run (plural ("Hear only", tracks.size()), "track.isolate(" + listOf (tracks) + ")"); }
void unsoloAll (Workspace& w)                                   { w.perform<commands::TrackUnsolo> ({}, "Solo off"); }

bool isAnySoloed (const Scene& scene)
{
    return std::any_of (scene.trackList().begin(), scene.trackList().end(), [] (auto& t) { return t.solo; });
}
}
