#include "MixerView.h"
#include "commands/SendCommands.h"
#include "commands/TrackCommands.h"
#include "ui/devices/DeviceActions.h"

namespace daw::ui
{
MixerView::MixerView (Workspace& w) : workspace (w), master (w, *this, masterChannel), loudness (w)
{
    setTitle ("Mixer");
    setOpaque (true);
    for (auto* c : std::initializer_list<juce::Component*> { &widths, &addGroup, &viewport, &master, &loudness }) addAndMakeVisible (c);
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (false, true);
    viewport.setScrollBarThickness (12);

    widths.setSelected (1);
    widths.onChange = [this] (int i)
    {
        widthMode = std::array { StripWidth::narrow, StripWidth::normal, StripWidth::wide }[(std::size_t) i];
        resized();
        showCurrent();
    };
    addGroup.onClick = [this]
    {
        // Selected strips go into it; the master can't.
        std::vector<TrackRef> members;
        for (int t : workspace.selection.tracks()) if (t > 0 && workspace.selection.tracks().size() > 1) members.push_back ({ t });
        commands::TrackGroup::Args args { "Group", {} };
        if (! members.empty()) args.tracks = std::move (members);
        if (const auto added = workspace.perform<commands::TrackGroup> (args)) workspace.selectTrack (added->number);
    };

    workspace.addListener (this);
    workspace.selection.addListener (this);
    workspace.clock.add (*this);
    rebuild();
}

MixerView::~MixerView()
{
    workspace.clock.remove (*this);
    workspace.selection.removeListener (this);
    workspace.removeListener (this);
}

//==============================================================================
void MixerView::rebuild()
{
    const auto& tracks = workspace.scene.trackList();
    std::vector<std::unique_ptr<MixerStrip>> next;

    for (auto& t : tracks)
    {
        const auto old = std::find_if (strips.begin(), strips.end(), [&] (auto& s) { return s != nullptr && s->channel == t.number; });

        if (old != strips.end())
        {
            next.push_back (std::move (*old));
            continue;
        }

        next.push_back (std::make_unique<MixerStrip> (workspace, *this, t.number));
        next.back()->onRename = [this] (int track) { if (onRenameTrack) onRenameTrack (track); };
        content.addAndMakeVisible (*next.back());
    }

    slotDrag = {};
    strips = std::move (next);
    resized();
}

void MixerView::sceneChanged (int parts)
{
    if ((parts & (Scene::tracks | Scene::mixer | Scene::devices)) == 0) return;

    const auto& tracks = workspace.scene.trackList();
    const bool isSame = strips.size() == tracks.size() && std::equal (strips.begin(), strips.end(), tracks.begin(), [] (auto& s, auto& t) { return s->channel == t.number; });
    if (! isSame) rebuild();
    for (auto& s : strips) s->update();
    master.update();
}

void MixerView::selectionChanged()
{
    for (auto& s : strips) s->repaint();
    master.repaint();
    showCurrent();
}

void MixerView::visibilityChanged()     { if (isVisible()) showCurrent(); }

void MixerView::showCurrent()
{
    const auto* s = strip (workspace.selection.track());
    if (s == nullptr || s == &master || isMouseButtonDown (true)) return;
    const auto shown = viewport.getViewArea();
    if (s->getX() < shown.getX())               viewport.setViewPosition (s->getX(), 0);
    else if (s->getRight() > shown.getRight())  viewport.setViewPosition (s->getRight() - shown.getWidth(), 0);
}

void MixerView::frame (double)
{
    if (! isShowing()) return;
    const auto shown = viewport.getViewArea();
    for (auto& s : strips) if (s->getBounds().intersects (shown)) s->showLevels();
    master.showLevels();
    loudness.showLoudness();
}

MixerStrip* MixerView::strip (int channel) const
{
    if (channel == masterChannel) return const_cast<MixerStrip*> (&master);
    for (auto& s : strips) if (s->channel == channel) return s.get();
    return nullptr;
}

MixerStrip* MixerView::stripAt (juce::Point<int> screenPosition)
{
    if (master.getScreenBounds().contains (screenPosition)) return &master;
    if (! viewport.getScreenBounds().contains (screenPosition)) return nullptr;
    for (auto& s : strips) if (s->getScreenBounds().contains (screenPosition)) return s.get();
    return nullptr;
}

//==============================================================================
juce::Rectangle<int> MixerView::stripArea() const   { return getLocalBounds().withTrimmedTop (size::toolbar); }

void MixerView::resized()
{
    auto area = stripArea();
    auto bar = getLocalBounds().removeFromTop (size::toolbar).withTrimmedBottom (1).reduced (size::inset, 0).withSizeKeepingCentre (juce::jmax (0, getWidth() - 2 * size::inset), size::controlHeight);
    widths.setBounds (bar.removeFromLeft (widths.idealWidth()));
    bar.removeFromLeft (size::groupGap);
    addGroup.setBounds (bar.removeFromLeft (addGroup.idealWidth()));

    auto right = area.removeFromRight (masterWidth);
    area.removeFromRight (4);
    area.removeFromLeft (labelWidth);

    const int each = (int) widthMode, total = each * (int) strips.size();
    const int height = area.getHeight() - (total > area.getWidth() ? viewport.getScrollBarThickness() : 0);
    viewport.setBounds (area);
    content.setSize (juce::jmax (1, total), juce::jmax (1, height));

    for (int x = 0; auto& s : strips)
    {
        s->setWidthMode (widthMode);
        s->setBounds (x, 0, each, height);
        x += each;
    }

    master.setBounds (right.withHeight (height));
    const auto l = master.layout();
    const auto space = l.sends.getUnion (l.pan).getUnion (l.toggles);
    loudness.setVisible (space.getHeight() >= 22);
    loudness.setBounds (space.translated (right.getX(), right.getY()).reduced (2, 0));
    repaint();
}

void MixerView::paint (juce::Graphics& g)
{
    g.fillAll (colour::panel);
    const auto toolbar = getLocalBounds().removeFromTop (size::toolbar);
    g.setColour (colour::raised);
    g.fillRect (toolbar);
    g.setColour (colour::ground);
    g.fillRect (toolbar.withTop (toolbar.getBottom() - 1));

    const auto area = stripArea();
    g.fillRect (labelWidth - 1, area.getY(), 1, area.getHeight());
    g.fillRect (getWidth() - masterWidth - 4, area.getY(), 4, area.getHeight());

    const StripLayout l (area.withHeight (master.getHeight()).withWidth (labelWidth), StripWidth::normal);
    const auto label = [&] (const char* text, juce::Rectangle<int> row) { if (! row.isEmpty()) drawText (g, text, TextStyle::small, row.withX (8).withWidth (labelWidth - 12)); };
    g.setColour (colour::text2);
    label ("Inserts", l.slots.withHeight (juce::jmin (l.slots.getHeight(), StripLayout::slotHeight)));
    label ("Sends", l.sends.withHeight (juce::jmin (l.sends.getHeight(), StripLayout::sendHeight)));
    label ("Pan", l.pan);
    label ("Level", l.level);
    label ("Peak", l.peak);
    label ("Output", l.output);

    for (int db : { 6, 0, -6, -12, -24, -36 })
        drawText (g, db > 0 ? "+6" : juce::String (std::abs (db)), TextStyle::small, juce::Rectangle<int> (8, juce::roundToInt (l.yOf (db)) - 7, 24, 14), juce::Justification::centredRight);
}

//==============================================================================
void MixerView::beginChange (const juce::String& label)
{
    ValueControl::finishWheelEdit();
    values.clear();
    levelsBefore.clear();
    for (int n : workspace.selection.tracks())
        if (const auto* t = workspace.scene.track (n)) levelsBefore.push_back ({ n, t->volume });
    sendBefore.reset();
    change.emplace (workspace, label);
}

void MixerView::setLevel (int channel, double db)
{
    if (! change) return;
    const auto* t = workspace.scene.track (channel);
    const auto text = [] (double v) { return juce::String (juce::jlimit (-100.0, 6.0, v), 2).toStdString(); };
    values = { { channelRef (channel), "vol", text (db) } };

    const auto own = std::find_if (levelsBefore.begin(), levelsBefore.end(), [&] (auto& l) { return l.first == channel; });
    if (t != nullptr && own != levelsBefore.end())
        for (auto& [number, before] : levelsBefore)
            if (number != channel) values.push_back ({ trackRef (number), "vol", text (before + db - own->second) });

    if (const auto status = change->update (values); ! status) workspace.report (status.error());
}

void MixerView::setPan (int channel, double v)
{
    if (! change) return;
    if (const auto status = change->update ({ { channelRef (channel), "pan", juce::String (juce::roundToInt (v)).toStdString() } }); ! status) workspace.report (status.error());
}

void MixerView::setSend (int from, int to, double db)
{
    if (! change) return;

    // Looked up at the start: a send that this drag makes is made again by every step of it.
    if (! sendBefore)
    {
        sendBefore = 0;
        if (const auto* t = workspace.scene.track (from))
            for (auto& s : t->sends) if (s.to == to) sendBefore = s.number;
    }

    const auto status = *sendBefore != 0 ? change->update ({ { deviceRef (*sendBefore), "level", juce::String (db, 2).toStdString() } })
                                         : Status (Ok {});
    if (! status) return workspace.report (status.error());
    if (*sendBefore != 0) return;

    if (const auto added = change->update<commands::SendAdd> ({ TrackRef { from }, TrackRef { to }, db, false }); ! added) workspace.report (added.error());
}

void MixerView::endChange (bool shouldKeep)
{
    toggled.clear();
    toggleTo.clear();
    if (change && shouldKeep) change->commit();
    change.reset();
}

void MixerView::toggle (MixerStrip& s, bool isSolo)
{
    const auto* t = workspace.scene.track (s.channel);
    if (t == nullptr || std::find (toggled.begin(), toggled.end(), s.channel) != toggled.end()) return;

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

//==============================================================================
/** The channel beside the current one, with the master after the last strip. */
int MixerView::neighbour (int by) const
{
    std::vector<int> order;
    for (auto& s : strips) order.push_back (s->channel);
    order.push_back (masterChannel);
    const auto here = std::find (order.begin(), order.end(), workspace.selection.track());
    if (here == order.end()) return order.front();
    return order[(std::size_t) juce::jlimit (0, (int) order.size() - 1, (int) (here - order.begin()) + by)];
}

bool MixerView::canPerform (Action a) const
{
    switch (a)
    {
        case Action::nudgeLeft:
        case Action::nudgeRight:
        case Action::selectAll:     return true;
        case Action::nudgeUp:
        case Action::nudgeDown:     return ! workspace.scene.devicesOn (workspace.selection.track()).empty();
        case Action::remove:
        case Action::duplicate:     return workspace.selection.device() != 0;
        default:                    return false;
    }
}

void MixerView::performAction (Action a)
{
    const int device = workspace.selection.device();

    switch (a)
    {
        case Action::nudgeLeft:     workspace.selectTrack (neighbour (-1)); break;
        case Action::nudgeRight:    workspace.selectTrack (neighbour (1)); break;
        case Action::remove:        deleteDevice (workspace, device); break;
        case Action::duplicate:     copyDevice (workspace, device); break;

        case Action::selectAll:
        {
            std::vector<int> all;
            for (auto& s : strips) all.push_back (s->channel);
            if (! all.empty()) workspace.selection.setTracks (all, workspace.selection.track() > 0 ? workspace.selection.track() : all.front());
            break;
        }

        case Action::nudgeUp:
        case Action::nudgeDown:
        {
            const auto& chain = workspace.scene.devicesOn (workspace.selection.track());
            int place = a == Action::nudgeDown ? -1 : (int) chain.size();
            for (std::size_t i = 0; i < chain.size(); ++i) if (chain[i].number == device) place = (int) i;
            place = juce::jlimit (0, (int) chain.size() - 1, place + (a == Action::nudgeDown ? 1 : -1));
            workspace.selection.setDevice (chain[(std::size_t) place].number);
            break;
        }

        default: break;
    }
}

bool MixerView::stepBack()
{
    if (ValueControl::cancelDrag() || cancelSlotDrag()) return true;

    if (change)
    {
        endChange (false);
        return true;
    }

    if (workspace.selection.device() == 0) return false;
    workspace.selection.setDevice (0);
    return true;
}
}
