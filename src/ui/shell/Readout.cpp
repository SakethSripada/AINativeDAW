#include "Readout.h"
#include "model/MusicalKey.h"
#include "ui/support/KeyMenu.h"
#include "ui/support/TimeText.h"
#include <numeric>

namespace daw::ui
{
namespace
{
constexpr std::array widths { 98, 84, 84, 58, 64 }, tightWidths { 74, 72, 72, 54, 60 };

void paintField (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& value, const char* label, bool isHovered)
{
    if (isHovered) fillRounded (g, area.reduced (2).toFloat(), colour::panel, innerRadius (size::radiusGroup, 2.0f));

    area.removeFromLeft (10);
    g.setColour (colour::text);
    drawText (g, value, TextStyle::display, area.withHeight (20).translated (0, 2));
    g.setColour (isHovered ? colour::text2 : colour::text3);
    drawText (g, label, TextStyle::small, area.withTop (area.getBottom() - 13).withHeight (11));
}

ValueSpec tempoSpec()
{
    ValueSpec spec;
    spec.name = "Tempo";
    spec.range = { 20.0, 300.0 };
    spec.initial = 140.0;
    spec.travel = 560.0;                // half a beat per minute for each pixel
    spec.print = [] (double v) { return juce::String (v, 2); };
    return spec;
}
}

Readout::Tempo::Tempo() : ValueControl (tempoSpec()) {}
void Readout::Tempo::paint (juce::Graphics& g)
{
    paintField (g, getLocalBounds(), text(), "Tempo", isMouseOverOrDragging());
    drawFocusRing (g, *this, getLocalBounds().toFloat().reduced (1.0f));
}

Readout::Readout (Workspace& w) : workspace (w)
{
    setTitle ("Position and tempo");
    addAndMakeVisible (tempo);
    tempo.onBegin = [this] { drag.emplace (workspace, "Tempo"); };
    tempo.onChange = [this] (double v)
    {
        // Whole numbers unless Shift asks for finer ones, or the value was typed.
        if (tempo.isMouseButtonDown() && ! juce::ModifierKeys::currentModifiers.isShiftDown()) v = std::round (v);
        if (drag) (void) drag->update ({ { { Kind::song, 0 }, "tempo", juce::String (v, 2).toStdString() } });
    };
    tempo.onEnd = [this] (bool shouldKeep)
    {
        if (drag && shouldKeep) drag->commit();
        drag.reset();
        tempo.setValue (workspace.scene.tempo());
    };

    workspace.addListener (this);
    workspace.clock.add (*this);
    sceneChanged (Scene::everything);
    frame (0.0);
}

Readout::~Readout()
{
    workspace.clock.remove (*this);
    workspace.removeListener (this);
}

juce::Rectangle<int> Readout::areaOf (Field f) const
{
    const auto& all = getWidth() < idealWidth ? tightWidths : widths;
    const int x = std::accumulate (all.begin(), all.begin() + f, 0);
    return { x, 0, f < none ? all[(std::size_t) f] : 0, getHeight() };
}

Readout::Field Readout::fieldAt (int x) const
{
    for (int f = 0; f < none; ++f) if (areaOf ((Field) f).contains (x, 1)) return (Field) f;
    return none;
}

void Readout::resized()             { tempo.setBounds (areaOf (tempoField).reduced (1)); }

void Readout::paint (juce::Graphics& g)
{
    drawSunk (g, getLocalBounds().toFloat(), size::radiusGroup, colour::deep);
    const auto songKey = MusicalKey::parse (workspace.scene.key());
    paintField (g, areaOf (bar).reduced (1), barText, "Bar", false);
    paintField (g, areaOf (time).reduced (1), timeText, "Time", false);
    paintField (g, areaOf (meter).reduced (1), workspace.scene.meter(), "Time sig", hovered == meter);
    paintField (g, areaOf (key).reduced (1), songKey ? songKey->shortName() : juce::String ("None"), "Key", hovered == key);
}

void Readout::frame (double)
{
    const auto position = ui::barText (workspace.scene, workspace.transport.position(), true);
    const auto clock = clockText (workspace.transport.seconds());
    if (std::exchange (barText, position) != position) repaint (areaOf (bar).withHeight (26));
    if (std::exchange (timeText, clock) != clock)      repaint (areaOf (time).withHeight (26));
}

void Readout::sceneChanged (int parts)
{
    if ((parts & Scene::song) == 0) return;
    if (! tempo.isMouseButtonDown()) tempo.setValue (workspace.scene.tempo()); else tempo.repaint();
    repaint();
}

void Readout::mouseMove (const juce::MouseEvent& e)
{
    if (const auto now = fieldAt (e.x); std::exchange (hovered, now) != now) repaint();
}

void Readout::mouseExit (const juce::MouseEvent&)
{
    if (std::exchange (hovered, none) != none) repaint();
}

void Readout::mouseDown (const juce::MouseEvent& e)
{
    const auto field = fieldAt (e.x);
    if (field == meter) showMeters();
    if (field == key) showKeys();
}

void Readout::showMeters()
{
    juce::PopupMenu menu;
    for (auto* m : { "4/4", "3/4", "2/4", "5/4", "7/4", "6/8", "7/8", "9/8", "12/8" })
        menu.addItem (m, true, workspace.scene.meter() == m, [this, m] { workspace.setProperty ({ Kind::song, 0 }, "meter", m); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (areaOf (meter))).withStandardItemHeight (24));
}

void Readout::showKeys()
{
    const auto now = MusicalKey::parse (workspace.scene.key());
    juce::PopupMenu menu;
    menu.addItem ("No key", true, ! now, [this] { workspace.setProperty ({ Kind::song, 0 }, "key", {}); });
    menu.addSeparator();

    int i = 0;
    for (auto& k : allKeys())
    {
        if (++i == 13) menu.addColumnBreak();
        menu.addItem (k.name(), true, now && now->toText() == k.toText(), [this, k] { workspace.setProperty ({ Kind::song, 0 }, "key", k.toText()); });
    }

    menu.addSeparator();
    addOtherScales (menu, workspace);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (areaOf (key))).withStandardItemHeight (24));
}

Hint Readout::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    switch (fieldAt (p.x))
    {
        case bar:       return { "Bar, beat, sixteenth", {} };
        case time:      return { "Time", {} };
        case meter:     return { "Time signature", { { "Click", "Change" } } };
        case key:       return { "Key of the song", { { "Click", "Change" } } };
        case tempoField:
        case none:      break;
    }

    return {};
}
}
