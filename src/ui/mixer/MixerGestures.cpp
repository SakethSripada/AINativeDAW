#include "MixerView.h"
#include "commands/Properties.h"
#include "commands/SendCommands.h"
#include "ui/devices/DeviceActions.h"

/** What strips change together, each drag as one undo step. */
namespace daw::ui
{
namespace
{
/** Below this a fader is all but silent, and how far it goes up says nothing about where others belong. */
constexpr double lowestToFollow = -60.0;
}

std::vector<int> MixerView::tracksWith (int channel) const
{
    if (channel <= 0 || ! workspace.selection.hasTrack (channel)) return { channel };
    std::vector<int> tracks;
    for (int n : workspace.selection.tracks()) if (n > 0) tracks.push_back (n);
    return tracks;
}

void MixerView::scrollSends (int by)
{
    const int last = juce::jmax (0, (int) workspace.scene.receivers().size() - master.layout().visibleSends);
    const int next = juce::jlimit (0, last, topSend + by);
    if (std::exchange (topSend, next) == next) return;
    for (auto& s : strips) s->repaint();
    labels.repaint();
}

void MixerView::setSendOnFaders (int receiver)
{
    ValueControl::finishWheelEdit();
    receiverOnFaders = receiver;
    updateStrips();
}

void MixerView::beginChange (const juce::String& label)
{
    ValueControl::finishWheelEdit();
    values.clear();
    levelsBefore.clear();
    for (int n : workspace.selection.tracks())
        if (const auto* t = workspace.scene.track (n)) levelsBefore.push_back ({ n, t->volume });
    sendsBefore.reset();
    change.emplace (workspace, label);
}

void MixerView::setLevel (int channel, double db)
{
    if (! change) return;
    const auto* t = workspace.scene.track (channel);
    const auto text = [] (double v) { return juce::String (juce::jlimit (-100.0, 6.0, v), 2).toStdString(); };
    values = { { channelRef (channel), "vol", text (db) } };

    const auto own = std::find_if (levelsBefore.begin(), levelsBefore.end(), [&] (auto& l) { return l.first == channel; });
    if (t != nullptr && own != levelsBefore.end() && own->second > lowestToFollow)
        for (auto& [number, before] : levelsBefore)
            if (number != channel) values.push_back ({ trackRef (number), "vol", text (before + db - own->second) });

    if (const auto status = change->update (values); ! status) workspace.report (status.error());
}

void MixerView::setPan (int channel, double v)
{
    if (! change) return;
    if (const auto status = change->update ({ { channelRef (channel), "pan", juce::String (juce::roundToInt (v)).toStdString() } }); ! status) workspace.report (status.error());
}

void MixerView::setStereoWidth (int channel, double percent)
{
    if (! change) return;
    if (const auto status = change->update ({ { channelRef (channel), "width", juce::String (juce::roundToInt (percent)).toStdString() + "%" } }); ! status) workspace.report (status.error());
}

/** Whether what comes out of a track goes into another, directly or not. */
bool MixerView::feeds (int from, int to) const
{
    std::vector<int> open { from };
    std::set<int> seen;

    while (! open.empty())
    {
        const int n = open.back();
        open.pop_back();
        if (n == to) return true;
        const auto* t = workspace.scene.track (n);
        if (t == nullptr || ! seen.insert (n).second) continue;
        open.push_back (t->parent);
        for (auto& s : t->sends) open.push_back (s.to);
        for (auto& listener : workspace.scene.trackList())
            for (auto& d : workspace.scene.devicesOn (listener.number)) if (d.listensTo == n) open.push_back (listener.number);
    }

    return false;
}

/** The other selected tracks that send there too move as far. If this one doesn't yet, all that don't begin to, at the same level. */
void MixerView::setSend (int from, int to, double db)
{
    if (! change) return;

    // Looked up at the start: a send that this drag makes is made again by every step of it.
    if (! sendsBefore)
    {
        sendsBefore.emplace();
        for (int n : tracksWith (from))
        {
            if (n == to) continue;
            const auto* t = workspace.scene.track (n);
            SendBefore before { n };
            for (auto& s : t->sends) if (s.to == to) before = { n, s.number, s.level };
            if (n == from || before.send != 0 || ! feeds (to, n)) sendsBefore->push_back (before);
        }
    }

    const auto own = std::find_if (sendsBefore->begin(), sendsBefore->end(), [&] (auto& s) { return s.from == from; });
    if (own == sendsBefore->end()) return;

    const auto status = change->updateWith ([&] (commands::Transaction& t) -> Status
    {
        for (auto& s : *sendsBefore)
        {
            const bool isOwn = s.from == from;
            if (! isOwn && s.send != 0 && (own->send == 0 || own->level <= lowestToFollow)) continue;
            const double level = juce::jlimit (-100.0, 6.0, isOwn || own->send == 0 ? db : s.level + db - own->level);

            if (s.send != 0)
            {
                const auto property = commands::findProperty (t.project, deviceRef (s.send), "level");
                if (! property) return property.error();
                if (auto done = commands::setProperty (t, deviceRef (s.send), *property, juce::String (level, 2).toStdString()); ! done) return done;
            }
            else if (own->send == 0)
            {
                if (const auto added = commands::SendAdd::run (t, { TrackRef { s.from }, TrackRef { to }, level, false }); ! added) return added.error();
            }
        }

        return Ok {};
    });

    if (! status) workspace.report (status.error());
}

void MixerView::endChange (bool shouldKeep)
{
    toggled.clear();
    toggleTo.clear();
    if (change && shouldKeep) change->commit();
    change.reset();
    if (rowsNow() != shownRows) resized();
}

void MixerView::toggle (MixerStrip& s, bool isSolo)
{
    const auto* t = workspace.scene.track (s.channel);
    if (t == nullptr || isPressCanceled || std::find (toggled.begin(), toggled.end(), s.channel) != toggled.end()) return;

    if (toggled.empty())
    {
        beginChange (isSolo ? "Solo" : "Mute");
        toggleTo = (isSolo ? t->solo : t->mute) ? "off" : "on";

        // The button of one selected strip speaks for all of them.
        if (workspace.selection.hasTrack (s.channel)) toggled = workspace.selection.tracks();
    }

    if (std::find (toggled.begin(), toggled.end(), s.channel) == toggled.end()) toggled.push_back (s.channel);
    values.clear();
    for (int n : toggled) if (n > 0) values.push_back ({ trackRef (n), isSolo ? "solo" : "mute", toggleTo.toStdString() });
    if (const auto status = change->update (values); ! status) workspace.report (status.error());
}

void MixerView::dragSlot (int device, juce::Point<int> screenPosition)
{
    if (isPressCanceled) return;
    auto* over = stripAt (screenPosition);
    if (slotDrag.over != nullptr && slotDrag.over != over) slotDrag.over->showInsertion (-1);
    slotDrag = { device, over, over != nullptr ? over->insertionAt (over->getLocalPoint (nullptr, screenPosition)) : 0 };
    if (over != nullptr) over->showInsertion (slotDrag.index);
}

void MixerView::dropSlot (juce::ModifierKeys mods)
{
    const auto drop = std::exchange (slotDrag, {});
    if (drop.over == nullptr) return;
    drop.over->showInsertion (-1);
    placeDevice (workspace, drop.device, drop.over->channel, drop.index, mods.isAltDown());
}

bool MixerView::cancelSlotDrag()
{
    const auto drag = std::exchange (slotDrag, {});
    if (drag.over != nullptr) drag.over->showInsertion (-1);
    return drag.device != 0;
}
}
