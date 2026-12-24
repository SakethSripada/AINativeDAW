#include "SectionStrip.h"
#include "commands/SectionCommands.h"
#include "ui/support/Prompt.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"
#include "ui/support/timeline/OwnDrag.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
SectionStrip::SectionStrip (Workspace& w, const ArrangementState& s, Timeline& t) : workspace (w), state (s), timeline (t)
{
    setOpaque (true);
    setTitle ("Sections");
}

juce::Rectangle<int> SectionStrip::areaOf (const SectionItem& s) const
{
    const int left = juce::roundToInt (state.axis.toX (s.start)), right = juce::roundToInt (state.axis.toX (s.end));
    return { left + 1, 3, juce::jmax (1, right - left - 1), height - 4 };
}

const SectionItem* SectionStrip::sectionAt (int x) const
{
    for (auto& s : workspace.scene.sectionList())
        if (const auto area = areaOf (s); x >= area.getX() - 1 && x < area.getRight())
            return &s;

    return nullptr;
}

bool SectionStrip::isOnEdge (const SectionItem& s, int x) const
{
    const auto area = areaOf (s);
    return area.getWidth() > 16 && x < area.getX() + 5;
}

/** Between two sections, or with Alt wherever the grid allows, which cuts what is there. */
Ticks SectionStrip::dropFor (Ticks t, bool isFree) const
{
    if (isFree) return std::max<Ticks> (0, workspace.scene.bars().snap (t, state.step (workspace.scene.bar())));

    const auto& sections = workspace.scene.sectionList();
    Ticks best = 0;

    for (auto& s : sections)
        for (auto border : { s.start, s.end })
            if (std::abs (border - t) < std::abs (best - t)) best = border;

    return best;
}

//==============================================================================
void SectionStrip::paint (juce::Graphics& g)
{
    g.fillAll (colour::recess);
    const auto chosen = workspace.selection.range();

    for (auto& s : workspace.scene.sectionList())
    {
        const auto area = areaOf (s);
        if (! area.intersects (g.getClipBounds())) continue;
        const bool isChosen = chosen && *chosen == TimeRange { s.start, s.end };
        if (isChosen) drawRaised (g, area.toFloat(), shade::onFace, size::radiusItem);
        else          fillRounded (g, area.toFloat(), colour::section, size::radiusItem);

        // The name stays in view while any of the section is.
        const auto text = area.withLeft (juce::jmax (area.getX(), 0)).reduced (6, 0);
        g.setColour (isChosen ? colour::ink : colour::text);
        if (text.getWidth() > 8) drawText (g, s.name, TextStyle::smallStrong, text);
    }

    if (drag != Drag::none)
    {
        g.setColour (colour::select);
        g.fillRect (juce::roundToInt (state.axis.toX (drop)) - 1, 0, 3, height);
    }
}

//==============================================================================
void SectionStrip::mouseDown (const juce::MouseEvent& e)
{
    const auto* s = sectionAt (e.x);
    pressed = s != nullptr ? s->number : 0;
    drag = Drag::none;
    if (s == nullptr) return;
    if (e.mods.isPopupMenu()) return showMenu (*s);

    grabsEdge = isOnEdge (*s, e.x);
    timeline.press (std::make_unique<OwnDrag> (OwnDrag::Parts { [this] (const juce::MouseEvent& at) { dragTo (at); },
                                                                    [this, clicks = e.getNumberOfClicks()] { release (clicks); },
                                                                    [this] { endDrag(); },
                                                                    [this] { return drag != Drag::none ? CanvasDrag::Edges::sideways : CanvasDrag::Edges::none; } }), e);
}

void SectionStrip::mouseDrag (const juce::MouseEvent& e)     { timeline.drag (e); }
void SectionStrip::mouseUp (const juce::MouseEvent& e)       { timeline.release (e); }

void SectionStrip::dragTo (const juce::MouseEvent& e)
{
    const auto* s = workspace.scene.section (pressed);
    if (s == nullptr || (drag == Drag::none && ! isRealDrag (e))) return;

    if (drag == Drag::none)
        drag = grabsEdge ? Drag::edge : e.mods.isShiftDown() ? Drag::copy : Drag::move;

    const auto t = state.axis.toTicks (e.x);
    drop = drag == Drag::edge ? std::max<Ticks> (0, workspace.scene.bars().snap (t, e.mods.isAltDown() ? 0 : state.step (workspace.scene.bar()))) : dropFor (t, e.mods.isAltDown());
    if (onDropMoved) onDropMoved (drop);
    repaint();
}

void SectionStrip::release (int clicks)
{
    const auto finished = drag;
    const int section = pressed;
    endDrag();

    if (finished != Drag::none)
        finish (finished, section, drop);
    else if (const auto* s = workspace.scene.section (section); s != nullptr && clicks == 1 && onSelect)
        onSelect ({ s->start, s->end });
}

void SectionStrip::endDrag()
{
    pressed = 0;
    if (std::exchange (drag, Drag::none) == Drag::none) return;
    if (onDropMoved) onDropMoved ({});
    repaint();
}

void SectionStrip::finish (Drag kind, int section, Ticks at)
{
    const auto* s = workspace.scene.section (section);
    if (s == nullptr) return;
    const auto position = workspace.session.project().toPosition (at);

    switch (kind)
    {
        case Drag::move:    if (at < s->start || at > s->end) workspace.perform<commands::SectionMove> ({ { section }, position }); break;
        case Drag::copy:    copy (section, at); break;
        case Drag::edge:    if (at != s->start) workspace.setProperty ({ Kind::section, section }, "start", toJuce (notation::printPosition (position))); break;
        case Drag::none:    break;
    }
}

void SectionStrip::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const auto* s = sectionAt (e.x)) rename (s->number);
    else                                 add (state.axis.toTicks (e.x));
}

void SectionStrip::mouseMove (const juce::MouseEvent& e)
{
    const auto* s = sectionAt (e.x);
    setMouseCursor (s != nullptr && isOnEdge (*s, e.x) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

//==============================================================================
void SectionStrip::add (Ticks at)
{
    const auto start = workspace.scene.bars().snapDown (std::max<Ticks> (0, at), workspace.scene.bar());
    const auto name = "Section " + juce::String (workspace.scene.sectionList().size() + 1);

    if (const auto added = workspace.perform<commands::SectionAdd> ({ name.toStdString(), workspace.session.project().toPosition (start) }))
        rename (added->number);
}

void SectionStrip::copy (int section, std::optional<Ticks> to)
{
    commands::SectionCopy::Args args { { section }, {}, {} };
    if (to) args.to = workspace.session.project().toPosition (*to);
    workspace.perform<commands::SectionCopy> (args);
}

void SectionStrip::rename (int section)
{
    const auto* s = workspace.scene.section (section);
    if (s == nullptr || ! isShowing()) return;
    askForText (*this, "Section name", s->name, [this, section] (juce::String name) { workspace.setProperty ({ Kind::section, section }, "name", name); });
}

void SectionStrip::showMenu (const SectionItem& s)
{
    juce::PopupMenu menu;
    const auto add = [&] (const char* text, Icon icon, std::function<void()> run)
    {
        juce::PopupMenu::Item row { juce::String (text) };
        row.image = iconDrawable (icon, colour::text2);
        row.action = std::move (run);
        menu.addItem (std::move (row));
    };

    const int number = s.number;
    const auto& map = workspace.scene.bars();
    const int first = map.barAt (s.start), end = map.barAt (s.end);
    const auto bars = "bars=" + juce::String (first) + ".." + juce::String (end);
    const bool isWholeBars = map.startOf (first) == s.start && map.startOf (end) == s.end;

    add ("Rename", Icon::pencil, [this, number] { rename (number); });
    add ("Duplicate", Icon::copy, [this, number] { copy (number, {}); });
    menu.addSeparator();
    add ("Remove name, keep clips", Icon::cross, [this, number] { workspace.perform<commands::SectionDelete> ({ { { number } } }); });
    if (isWholeBars) add ("Delete with clips", Icon::bin, [this, bars] { workspace.run ("Delete section", "time.delete(" + bars + ")"); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (200).withStandardItemHeight (24));
}

Hint SectionStrip::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (drag != Drag::none) return { "To bar " + barText (workspace.scene, drop), { { "Alt", drag == Drag::edge ? "Ignore grid" : "Anywhere on the grid" }, { "Esc", "Cancel" } } };
    const auto* s = sectionAt (p.x);
    if (s == nullptr) return { "Bar " + barText (workspace.scene, state.axis.toTicks (p.x)), { { "Double click", "New section" } } };
    if (isOnEdge (*s, p.x)) return { s->name, { { "Drag", "Move the border, not the clips" } } };
    return { s->name + ", " + lengthText (workspace.scene, s->end - s->start),
             { { "Click", "Set loop" }, { "Drag", "Move with its clips" }, { "Shift drag", "Copy" }, { "Double click", "Rename" } } };
}
}
