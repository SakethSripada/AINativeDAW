#include "DevicesView.h"
#include "ui/devices/DeviceActions.h"
#include "ui/support/WindowServices.h"

namespace daw::ui
{
DevicesView::DevicesView (Workspace& w) : workspace (w), pane (w, *this)
{
    setTitle ("Devices");
    setOpaque (true);
    addAndMakeVisible (viewport);
    addChildComponent (pane);
    addChildComponent (empty);
    viewport.setViewedComponent (&chain, false);
    viewport.setScrollBarThickness (12);
    chain.addAndMakeVisible (add);
    add.setIconColor (color::emptyMark);
    add.onClick = [this] { pick(); };

    viewport.onScroll = [this] { placePane(); };
    pane.onWidthChanged = [this] { resized(); };

    workspace.onShowModulator = [this] (int modulator, const std::optional<AutomationKey>& moved)
    {
        const auto* m = findModulator (workspace, modulator);
        if (m == nullptr) return;
        const auto home = commands::channelOf (workspace.session.project(), *m);
        const int channel = home.kind == Kind::master ? masterChannel : home.number;
        if (workspace.selection.track() != channel) workspace.selectTrack (channel);
        if (workspace.onOpenEditor) workspace.onOpenEditor (Editor::devices);

        // The control that was just connected stays where the pointer is, although the modulator opens in front of it.
        const auto* control = moved ? controlFor (*moved) : nullptr;
        const auto xOf = [this] (const juce::Component& c) { return getLocalPoint (&c, juce::Point<int>()).x; };
        const int before = control != nullptr ? xOf (*control) : 0;
        pane.choose (modulator);
        if (control == nullptr) return;
        viewport.setViewPosition (juce::jmax (0, viewport.getViewPositionX() + xOf (*control) - before), viewport.getViewPositionY());
        bringIntoView (chain.getLocalArea (control, control->getLocalBounds()));
    };

    workspace.addListener (this);
    workspace.selection.addListener (this);
    workspace.clock.add (*this);
    update();
}

DevicesView::~DevicesView()
{
    workspace.onShowModulator = {};
    workspace.clock.remove (*this);
    workspace.selection.removeListener (this);
    workspace.removeListener (this);
}

DevicePanel* DevicesView::panel (int device) const
{
    for (auto& p : panels) if (p->number == device) return p.get();
    return nullptr;
}

void DevicesView::pick()
{
    const auto from = empty.isVisible() ? empty.localAreaToGlobal (empty.getLocalBounds().withSizeKeepingCentre (4, 40)) : add.getScreenBounds();
    servicesOf (*this).pick ({ .what = PickerRequest::What::effect, .track = workspace.selection.track(), .from = from });
}

//==============================================================================
void DevicesView::sceneChanged (int parts)
{
    if ((parts & (Scene::devices | Scene::tracks)) != 0) update();
    else if ((parts & Scene::modulation) != 0) { pane.show (shownTrack); resized(); }
}

void DevicesView::selectionChanged()
{
    if (workspace.selection.track() != shownTrack) update();
    for (auto& p : panels) p->update();
    showDevice (workspace.selection.device());
}

void DevicesView::update()
{
    const int track = workspace.selection.track();
    if (std::exchange (shownTrack, track) != track) viewport.setViewPosition (0, 0);

    std::vector<std::unique_ptr<DevicePanel>> next;
    const auto& list = workspace.scene.devicesOn (track);

    for (auto& d : list)
    {
        const auto old = std::find_if (panels.begin(), panels.end(), [&] (auto& p) { return p != nullptr && p->number == d.number; });

        // A plugin that has loaded since, or stopped, needs another view.
        if (old != panels.end() && ((*old)->body() == nullptr) == d.isBroken)
        {
            next.push_back (std::move (*old));
        }
        else
        {
            next.push_back (std::make_unique<DevicePanel> (workspace, d));
            next.back()->onDrag = [this, number = d.number] (juce::Point<int> at) { drag (number, at); };
            next.back()->onDrop = [this] (juce::ModifierKeys mods) { drop (mods); };
            chain.addAndMakeVisible (*next.back());
        }
    }

    panels = std::move (next);
    dragged = 0;
    setInsertion (-1);
    for (auto& p : panels) p->update();

    viewport.setVisible (! panels.empty());
    pane.show (track);
    pane.setVisible (! panels.empty() || ! modulatorsOn (workspace, track).empty());
    if (track == 0)             empty.show ("Add a track, then choose its instrument and effects here");
    else if (panels.empty())    empty.show ((track == masterChannel ? juce::String ("The master") : workspace.scene.track (track)->name) + " has no devices yet", "Add a device", [this] { pick(); });
    else                        empty.setVisible (false);

    resized();
    repaint();
    captionChanged();
}

std::optional<Pane::Caption> DevicesView::caption() const
{
    if (shownTrack == 0) return {};
    const auto* t = workspace.scene.track (shownTrack);
    juce::String detail (panels.size());
    detail << (panels.size() == 1 ? " device" : " devices");
    if (latency >= 0.00005) detail << ", " << juce::String (latency * 1000.0, 1) << " ms latency";
    return Caption { t != nullptr ? t->color : color::on, t != nullptr ? t->name : juce::String ("Master"), detail };
}

void DevicesView::frame (double seconds)
{
    scrollAtEdge (seconds);
    if (! isShowing()) return;
    const auto view = viewport.getViewArea();
    for (auto& p : panels) if (p->getBounds().intersects (view)) p->refresh();
    if (pane.isVisible()) pane.refresh();

    // Plugins say their latency only once they are prepared to play.
    double now = 0.0;
    for (auto& p : panels)
        if (auto* plugin = workspace.session.project().device (p->number)) now += plugin->getLatencySeconds();
    if (std::exchange (latency, now) != now) captionChanged();
}

//==============================================================================
void DevicesView::resized()
{
    const auto seen = viewport.getViewPosition();
    auto area = getLocalBounds();
    if (pane.isVisible()) area.removeFromLeft (padding + pane.widthFor (getWidth()) + (panels.empty() ? 0 : between - padding));
    empty.setBounds (area);

    int width = padding;
    for (auto& p : panels) width += p->idealWidth() + between;
    width += addWidth + padding;

    const int least = DevicePanel::headerHeight + DeviceView::height + 2 * padding;
    const int bar = viewport.getScrollBarThickness();
    const bool isTall = getHeight() < least + (width > area.getWidth() ? bar : 0);
    const bool isWide = width > area.getWidth() - (isTall ? bar : 0);
    const int height = juce::jmax (least, getHeight() - (isWide ? bar : 0));
    const juce::Rectangle<int> room (area.getWidth() - (isTall ? bar : 0), getHeight() - (isWide ? bar : 0));
    width = juce::jmax (width, room.getWidth());

    // The viewport shows bars for whatever lies outside of it, so the chain gets its size and a place that suits
    // it at once. A shorter one that was scrolled would otherwise bring bars that nothing needs.
    viewport.setBounds (area);
    chain.setBounds (-juce::jlimit (0, width - room.getWidth(), seen.x), -juce::jlimit (0, juce::jmax (0, height - room.getHeight()), seen.y), width, height);

    int x = padding;
    for (auto& p : panels)
    {
        p->setBounds (x, padding, p->idealWidth(), height - 2 * padding);
        x += p->getWidth() + between;
    }

    add.setBounds (x, padding, addWidth, height - 2 * padding);
    chain.add = add.getBounds();
    placePane();
}

void DevicesView::placePane()
{
    if (pane.isVisible()) pane.setBounds (padding, padding - viewport.getViewPositionY(), pane.widthFor (getWidth()), chain.getHeight() - 2 * padding);
}

void DevicesView::paint (juce::Graphics& g)     { g.fillAll (color::recess); }

void DevicesView::visibilityChanged()
{
    if (isVisible()) showDevice (workspace.selection.device());
}

/** The one that is shown for a value, if there is any. */
const juce::Component* DevicesView::controlFor (const AutomationKey& key)
{
    const std::function<juce::Component* (juce::Component&)> find = [&] (juce::Component& c) -> juce::Component*
    {
        if (const auto* target = dynamic_cast<const ModulationTarget*> (&c); target != nullptr && target->modulationKey() == key) return &c;
        for (auto* child : c.getChildren()) if (child->isVisible()) if (auto* found = find (*child)) return found;
        return nullptr;
    };

    return find (chain);
}

/** Scrolls no further than it has to. An area that is too wide shows its start. */
void DevicesView::bringIntoView (juce::Rectangle<int> area)
{
    const auto view = viewport.getViewArea();
    if (area.getX() < view.getX() || area.getWidth() > view.getWidth()) viewport.setViewPosition (juce::jmax (0, area.getX() - padding), view.getY());
    else if (area.getRight() > view.getRight())                         viewport.setViewPosition (area.getRight() + padding - view.getWidth(), view.getY());
}

void DevicesView::showDevice (int device)
{
    const auto* p = panel (device);
    if (p != nullptr && ! p->isMouseButtonDown (true)) bringIntoView (p->getBounds());
}

/** A plain wheel moves along the chain, unless the chain is cut off below. */
void DevicesView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (chain.getHeight() > viewport.getMaximumVisibleHeight()) return Pane::mouseWheelMove (e, wheel);
    const float by = std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? wheel.deltaX : wheel.deltaY;
    viewport.setViewPosition (juce::jmax (0, viewport.getViewPositionX() - juce::roundToInt (by * 240.0f)), 0);
}

//==============================================================================
int DevicesView::insertionAt (int x) const
{
    return (int) std::count_if (panels.begin(), panels.end(), [&] (auto& p) { return x > p->getBounds().getCentreX(); });
}

int DevicesView::insertionX (int index) const
{
    return index < (int) panels.size() ? panels[(std::size_t) index]->getX() - between / 2 : panels.empty() ? padding : panels.back()->getRight() + between / 2;
}

void DevicesView::setInsertion (int index)
{
    dropIndex = index;
    const int x = index < 0 ? -1 : insertionX (index);
    if (std::exchange (chain.insertion, x) != x) chain.repaint();
}

void DevicesView::drag (int device, juce::Point<int> screenPosition)
{
    dragged = device;
    heldAt = screenPosition;
    setInsertion (insertionAt (chain.getLocalPoint (nullptr, screenPosition).x));
}

/** While a device or a modulator is held at an edge of the chain, however still. */
void DevicesView::scrollAtEdge (double seconds)
{
    const auto place = dragged != 0 ? std::optional (heldAt) : pane.dragPlace();
    if (! place) { steps.rest(); toScroll = {}; return; }

    // A modulator comes from the left of the chain, and has not reached it yet.
    const double step = steps.next (seconds);
    const auto here = viewport.getLocalPoint (nullptr, *place);
    if (dragged == 0 && here.x < 0) return;

    toScroll += juce::Point<double> (Timeline::edgeSpeed (here.x, viewport.getWidth()), Timeline::edgeSpeed (here.y, viewport.getHeight())) * step;
    const juce::Point<int> whole ((int) toScroll.x, (int) toScroll.y);
    toScroll -= whole.toDouble();

    const auto before = viewport.getViewPosition();
    viewport.setViewPosition (before + whole);
    if (viewport.getViewPosition() == before) return;
    if (dragged != 0) drag (dragged, heldAt); else pane.controlsMoved();
}

void DevicesView::drop (juce::ModifierKeys mods)
{
    const int device = std::exchange (dragged, 0), index = dropIndex;
    setInsertion (-1);
    if (device != 0 && index >= 0) placeDevice (workspace, device, shownTrack, index, mods.isAltDown());
}

//==============================================================================
bool DevicesView::canPerform (Action a) const
{
    switch (a)
    {
        case Action::nudgeLeft:
        case Action::nudgeRight:    return ! panels.empty();
        case Action::remove:
        case Action::duplicate:     return workspace.selection.device() != 0;
        default:                    return false;
    }
}

void DevicesView::performAction (Action a)
{
    const int device = workspace.selection.device();

    switch (a)
    {
        case Action::remove:        deleteDevice (workspace, device); break;
        case Action::duplicate:     copyDevice (workspace, device); break;

        case Action::nudgeLeft:
        case Action::nudgeRight:
        {
            int place = a == Action::nudgeRight ? -1 : (int) panels.size();
            for (std::size_t i = 0; i < panels.size(); ++i) if (panels[i]->number == device) place = (int) i;
            place = juce::jlimit (0, (int) panels.size() - 1, place + (a == Action::nudgeRight ? 1 : -1));
            workspace.selection.setDevice (panels[(std::size_t) place]->number);
            break;
        }

        default: break;
    }
}

bool DevicesView::stepBack()
{
    if (dragged != 0)
    {
        if (auto* p = panel (std::exchange (dragged, 0))) p->cancelDrag();
        setInsertion (-1);
        return true;
    }

    for (auto& p : panels) if (p->cancelDrag()) return true;
    if (pane.stepBack()) return true;
    if (workspace.selection.device() == 0) return false;
    workspace.selection.setDevice (0);
    return true;
}
}
