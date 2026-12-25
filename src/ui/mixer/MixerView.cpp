#include "MixerView.h"
#include "commands/TrackCommands.h"
#include "ui/devices/DeviceActions.h"
#include "ui/support/TrackMenu.h"
#include <map>

/** Which strips there are and where. MixerGestures.cpp has what they change together. */
namespace daw::ui
{
MixerView::MixerView (Workspace& w) : workspace (w), labels (w, *this), master (w, *this, masterChannel), masterPanel (w)
{
    setTitle ("Mixer");
    setOpaque (true);
    for (auto* c : std::initializer_list<juce::Component*> { &widths, &inserts, &sends, &routing, &addGroup, &sendLevels, &labels, &viewport, &master, &masterPanel }) addAndMakeVisible (c);
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (false, true);
    viewport.setScrollBarThickness (12);

    widths.onChange = [this] (int i) { choose ([i] (auto& c) { c.width = std::array { StripWidth::narrow, StripWidth::normal, StripWidth::wide }[(std::size_t) i]; }); };
    inserts.onClick = [this] { choose ([] (auto& c) { c.showsInserts = ! c.showsInserts; }); };
    sends.onClick = [this] { choose ([] (auto& c) { c.showsSends = ! c.showsSends; }); };
    routing.onClick = [this] { choose ([] (auto& c) { c.showsRouting = ! c.showsRouting; }); };
    labels.onTurnsWidth = [this] { choose ([] (auto& c) { c.turnsWidth = ! c.turnsWidth; }); };
    masterPanel.onTarget = [this] (int target) { choose ([target] (auto& c) { c.target = target; }); };
    sendLevels.onClick = [this] { setSendOnFaders (0); };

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
    showChoices();
    foldNewDrums();
    rebuild();
}

MixerView::~MixerView()
{
    workspace.clock.remove (*this);
    workspace.selection.removeListener (this);
    workspace.removeListener (this);
}

//==============================================================================
void MixerView::setChoices (const MixerChoices& c)
{
    chosen = c;
    showChoices();
    resized();
}

void MixerView::choose (const std::function<void (MixerChoices&)>& change)
{
    change (chosen);
    showChoices();
    resized();
    showCurrent();
    if (onChoices) onChoices (chosen);
}

void MixerView::showChoices()
{
    widths.setSelected (chosen.width == StripWidth::narrow ? 0 : chosen.width == StripWidth::normal ? 1 : 2);
    inserts.setToggleState (chosen.showsInserts, juce::dontSendNotification);
    sends.setToggleState (chosen.showsSends, juce::dontSendNotification);
    routing.setToggleState (chosen.showsRouting, juce::dontSendNotification);
    masterPanel.setTarget (chosen.target);
}

/** Whether a group that it is in, however deep, shows as one strip. */
bool MixerView::isHidden (const TrackItem& t) const
{
    for (const auto* p = workspace.scene.track (t.parent); p != nullptr; p = workspace.scene.track (p->parent)) if (folded.contains (p->number)) return true;
    return false;
}

std::vector<int> MixerView::shownTracks() const
{
    std::vector<int> shown;
    for (auto& t : workspace.scene.trackList()) if (! isHidden (t)) shown.push_back (t.number);
    return shown;
}

void MixerView::setFolded (int number, bool shouldFold)
{
    if (shouldFold) folded.insert (number); else folded.erase (number);

    // The strip that was clicked is still on the stack, but it is a group's own, which stays.
    rebuild();
    if (shouldFold) selectShown();
}

/** Nothing that can't be seen stays selected, where it would move along with others. */
void MixerView::selectShown()
{
    std::vector<int> rest;
    int current = workspace.selection.track();
    for (int n : workspace.selection.tracks())
        if (const auto* t = workspace.scene.track (n); t == nullptr || ! isHidden (*t)) rest.push_back (n);
    if (rest.size() == workspace.selection.tracks().size()) return;

    for (const auto* t = workspace.scene.track (current); t != nullptr && isHidden (*t); t = workspace.scene.track (t->parent)) current = t->parent;
    if (std::find (rest.begin(), rest.end(), current) == rest.end()) rest.push_back (current);
    workspace.selection.setTracks (std::move (rest), current);
}

/** Drums are one strip until someone wants to see them all, but strips that are in view don't go by themselves:
    only a group that comes with all of its tracks, as in a project that is opened, begins folded. */
void MixerView::foldNewDrums()
{
    std::map<int, bool> isNew;
    for (auto& t : workspace.scene.trackList()) if (t.isGroup && t.isDrums && ! knownTracks.contains (t.number)) isNew[t.number] = true;
    for (auto& t : workspace.scene.trackList())
        if (const auto group = isNew.find (t.parent); group != isNew.end() && knownTracks.contains (t.number)) group->second = false;
    for (auto& [group, isWhole] : isNew) if (isWhole) folded.insert (group);

    knownTracks.clear();
    for (auto& t : workspace.scene.trackList()) knownTracks.insert (t.number);
}

void MixerView::rebuild()
{
    std::vector<std::unique_ptr<MixerStrip>> next;

    for (int number : shownTracks())
    {
        const auto old = std::find_if (strips.begin(), strips.end(), [&] (auto& s) { return s != nullptr && s->channel == number; });

        if (old != strips.end())
        {
            next.push_back (std::move (*old));
            continue;
        }

        next.push_back (std::make_unique<MixerStrip> (workspace, *this, number));
        next.back()->onRename = [this] (int track) { askForTrackName (workspace, *this, track); };
        content.addAndMakeVisible (*next.back());
    }

    slotDrag = {};
    strips = std::move (next);
    resized();
}

StripRows MixerView::rowsNow() const
{
    StripRows r;
    r.slots = (int) workspace.scene.devicesOn (masterChannel).size();
    for (auto& s : strips) r.slots = juce::jmax (r.slots, (int) workspace.scene.devicesOn (s->channel).size());
    r.sends = (int) workspace.scene.receivers().size();
    r.hasInserts = chosen.showsInserts;
    r.hasSends = chosen.showsSends;
    r.hasRouting = chosen.showsRouting;
    r.isPeakBelow = chosen.width == StripWidth::narrow;
    return r;
}

void MixerView::sceneChanged (int parts)
{
    if ((parts & (Scene::tracks | Scene::mixer | Scene::devices)) == 0) return;

    if (workspace.scene.track (receiverOnFaders) == nullptr) receiverOnFaders = 0;
    foldNewDrums();
    const auto shown = shownTracks();
    const bool isSame = std::equal (strips.begin(), strips.end(), shown.begin(), shown.end(), [] (auto& s, int number) { return s->channel == number; });
    if (! isSame) rebuild();
    else if (! change && rowsNow() != shownRows) resized();         // nothing moves away under a drag
    updateStrips();
}

void MixerView::updateStrips()
{
    for (auto& s : strips) s->update();
    master.update();
    placeMasterPanel();
    masterPanel.update();
    labels.repaint();
    const auto* to = workspace.scene.track (receiverOnFaders);
    const auto text = to != nullptr ? "Faders send to " + to->name : juce::String();
    if (std::exchange (sendLevelsText, text) == text) return;
    sendLevels.setLabel (text);
    resized();
}

void MixerView::selectionChanged()
{
    for (auto& s : strips) s->repaint();
    master.repaint();
    showCurrent();
}

void MixerView::visibilityChanged()     { if (isVisible()) showCurrent(); }

/** A track that was asked for by name comes out of its folded group. */
void MixerView::reveal (const Destination& to)
{
    bool wasHidden = false;
    for (const auto* t = workspace.scene.track (to.track); t != nullptr; t = workspace.scene.track (t->parent)) wasHidden = folded.erase (t->parent) > 0 || wasHidden;
    if (wasHidden) rebuild();
    showCurrent();
}

void MixerView::showCurrent()
{
    // A track in a folded group shows as the group.
    const MixerStrip* s = nullptr;
    for (const auto* t = workspace.scene.track (workspace.selection.track()); t != nullptr && s == nullptr; t = workspace.scene.track (t->parent)) s = strip (t->number);
    if (s == nullptr || isMouseButtonDown (true)) return;
    const auto shown = viewport.getViewArea();
    if (s->getX() < shown.getX())               viewport.setViewPosition (s->getX(), 0);
    else if (s->getRight() > shown.getRight())  viewport.setViewPosition (s->getRight() - shown.getWidth(), 0);
}

void MixerView::frame (double)
{
    if (! isShowing()) return;
    const auto shown = viewport.getViewArea();
    for (auto& s : strips) if (s->getBounds().intersects (shown)) { s->showLevels(); s->showValues(); }
    master.showLevels();
    master.showValues();
    masterPanel.showLoudness();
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

/** Beside the lower end of the master's fader, so that it stays where it is whatever devices come above it. */
void MixerView::placeMasterPanel()
{
    const auto l = master.layout();
    const int top = l.slots.isEmpty() ? l.name.getBottom() : l.slots.getBottom() + StripLayout::sectionGap;
    const auto area = l.fader.withTop (juce::jmax (top, l.fader.getBottom() - MasterPanel::height));
    masterPanel.setBounds (area.withTrimmedLeft (72).withTrimmedRight (4).translated (master.getX(), master.getY()));
}

void MixerView::resized()
{
    auto area = stripArea();
    auto bar = getLocalBounds().removeFromTop (size::toolbar).reduced (size::inset, 0).withSizeKeepingCentre (juce::jmax (0, getWidth() - 2 * size::inset), size::controlHeight);
    const auto place = [&] (juce::Component& c, int width, int gap)
    {
        c.setVisible (width <= bar.getWidth());
        if (c.isVisible()) c.setBounds (bar.removeFromLeft (width));
        bar.removeFromLeft (gap);
    };
    if (receiverOnFaders != 0) place (sendLevels, juce::jmin (bar.getWidth(), sendLevels.idealWidth()), size::groupGap); else sendLevels.setVisible (false);
    place (widths, widths.idealWidth(), size::groupGap);
    place (inserts, inserts.idealWidth(), size::gap);
    place (sends, sends.idealWidth(), size::gap);
    place (routing, routing.idealWidth(), size::groupGap);
    place (addGroup, addGroup.idealWidth(), 0);

    area.removeFromRight (4);
    auto right = area.removeFromRight (masterWidth);
    area.removeFromRight (2);
    const auto left = area.removeFromLeft (MixerLabels::width);

    shownRows = rowsNow();
    const int each = (int) chosen.width, total = each * (int) strips.size();
    const int height = juce::jmax (1, area.getHeight() - (total > area.getWidth() ? viewport.getScrollBarThickness() : 0));
    viewport.setBounds (area);
    content.setSize (juce::jmax (1, total), height);

    for (int x = 0; auto& s : strips)
    {
        const juce::Rectangle<int> bounds (x, 0, each, height);
        if (s->getBounds() == bounds) s->arrange(); else s->setBounds (bounds);
        x += each;
    }

    labels.setBounds (left.withHeight (height));
    right.setHeight (height);
    if (master.getBounds() == right) master.arrange(); else master.setBounds (right);
    placeMasterPanel();
    scrollSends (0);
    repaint();
}

void MixerView::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    g.setColour (color::raised);
    g.fillRect (getLocalBounds().removeFromTop (size::toolbar));
}

//==============================================================================
/** The channel beside the current one, with the master after the last strip. */
int MixerView::neighbor (int by) const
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
        case Action::nudgeLeft:     workspace.selectTrack (neighbor (-1)); break;
        case Action::nudgeRight:    workspace.selectTrack (neighbor (1)); break;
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
    if (ValueControl::cancelDrag()) return true;
    if (cancelSlotDrag()) return isPressCanceled = true;

    if (change)
    {
        endChange (false);
        return isPressCanceled = true;
    }

    if (receiverOnFaders != 0)
    {
        setSendOnFaders (0);
        return true;
    }

    if (workspace.selection.device() == 0) return false;
    workspace.selection.setDevice (0);
    return true;
}
}
