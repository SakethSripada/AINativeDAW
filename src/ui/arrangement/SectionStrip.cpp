#include "SectionStrip.h"
#include "commands/SectionCommands.h"
#include "ui/support/PointerMenu.h"
#include "ui/support/Snap.h"
#include "ui/support/TimeText.h"
#include "ui/support/TrackMenu.h"
#include "ui/support/timeline/OwnDrag.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"
#include "ui/theme/TrackColors.h"
#include <algorithm>

namespace daw::ui
{
SectionStrip::SectionStrip (Workspace& w, const ArrangementState& s, Timeline& t) : workspace (w), state (s), timeline (t)
{
    setOpaque (true);
    setTitle ("Sections");
    addAndMakeVisible (more);
    more.onClick = [this]
    {
        // Inside of a section it is divided where the playhead is, and otherwise the next one follows the last.
        const auto& sections = workspace.scene.sectionList();
        const auto at = workspace.scene.bars().snapDown (workspace.transport.position(), workspace.scene.bar());
        const bool divides = std::ranges::any_of (sections, [=] (auto& s) { return s.start < at && at < s.end; });
        add (sections.empty() ? 0 : divides ? at : sections.back().end);
    };
}

juce::Rectangle<int> SectionStrip::areaOf (const SectionItem& s) const
{
    const int left = state.axis.pixelAt (s.start), right = state.axis.pixelAt (s.end);
    return { left + 1, 2, juce::jmax (1, right - left - 1), height - 4 };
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

void SectionStrip::refresh()
{
    const auto& sections = workspace.scene.sectionList();
    const int width = more.idealWidth(), end = sections.empty() ? 0 : areaOf (sections.back()).getRight() + 4;
    more.setBounds (juce::jlimit (0, juce::jmax (0, getWidth() - width), end), 1, width, height - 2);

    if (editor != nullptr)
        if (const auto* s = workspace.scene.section (edited))
            editor->setBounds (areaOf (*s).withLeft (juce::jmax (0, areaOf (*s).getX())).withWidth (juce::jmax (110, areaOf (*s).getWidth())));

    repaint();
}

//==============================================================================
void SectionStrip::paint (juce::Graphics& g)
{
    g.fillAll (color::recess);
    const auto chosen = workspace.selection.range();

    for (auto& s : workspace.scene.sectionList())
    {
        const auto area = areaOf (s);
        if (! area.intersects (g.getClipBounds())) continue;
        const bool isChosen = chosen && *chosen == TimeRange { s.start, s.end }, isHeld = drag != Drag::none && s.number == pressed;
        const auto& colors = TrackColors::of (s.color);
        fillRounded (g, area.toFloat(), isChosen || isHeld ? colors.base : s.number == hovered ? colors.bodySelected : colors.body, size::radiusItem);

        // The name stays in view while any of the section is.
        const auto text = area.withLeft (juce::jmax (area.getX(), 0)).reduced (6, 0);
        g.setColour (isChosen || isHeld ? color::ink : color::text);
        if (text.getWidth() > 8 && ! (editor != nullptr && s.number == edited)) drawText (g, s.name, TextStyle::smallStrong, text);
    }

    // The button stays in view, over the end of a section if need be.
    g.setColour (color::recess);
    g.fillRect (more.getBounds().withTop (0).withBottom (getHeight()).withLeft (more.getX() - 3));
}

//==============================================================================
void SectionStrip::mouseDown (const juce::MouseEvent& e)
{
    if (timeline.current() != nullptr) return;
    const auto* s = sectionAt (e.x);
    if (s == nullptr) return;
    if (e.mods.isPopupMenu()) return showMenu (*s, state.axis.toTicks (e.x));

    pressed = s->number;
    drag = Drag::none;
    drop = -1;
    before = workspace.scene.sectionList();
    grabbedAt = state.axis.toTicks (e.x) - s->start;
    grabsEdge = isOnEdge (*s, e.x);
    timeline.press (std::make_unique<OwnDrag> (OwnDrag::Parts { [this] (const juce::MouseEvent& at) { dragTo (at); },
                                                                    [this, clicks = e.getNumberOfClicks()] { endDrag (true, clicks); },
                                                                    [this] { endDrag (false, 0); },
                                                                    [this] { return drag != Drag::none ? CanvasDrag::Edges::sideways : CanvasDrag::Edges::none; } }), e);
}

void SectionStrip::mouseDrag (const juce::MouseEvent& e)     { timeline.drag (e); }
void SectionStrip::mouseUp (const juce::MouseEvent& e)       { timeline.release (e); }

/** Behind the sections whose middle the start of the held one has passed, or with Alt wherever the grid
    allows, which cuts what is there. The place is in the song as it was before the drag. */
Ticks SectionStrip::dropFor (Ticks pointer, bool isFree) const
{
    if (isFree) return std::max<Ticks> (0, workspace.scene.bars().snap (pointer, state.step (workspace.scene.bar())));

    Ticks place = before.front().start, start = place;

    for (auto& s : before)
    {
        if (s.number == pressed && drag == Drag::move) continue;
        const auto length = s.end - s.start;
        if (pointer - grabbedAt <= start + length / 2) return s.start;
        start += length;
        place = s.end;
    }

    return place;
}

/** A border stays between those on either side of it. */
Ticks SectionStrip::betweenNeighbors (Ticks at) const
{
    const auto held = std::find_if (before.begin(), before.end(), [this] (auto& s) { return s.number == pressed; });
    if (held == before.end()) return at;
    constexpr Ticks least = notation::ticksPerBeat;
    const Ticks first = held == before.begin() ? 0 : std::min (held->start, std::prev (held)->start + least);
    const Ticks last = std::next (held) == before.end() ? std::max (held->start, at) : std::max (held->start, held->end - least);
    return std::clamp (at, first, last);
}

void SectionStrip::dragTo (const juce::MouseEvent& e)
{
    if (drag == Drag::none)
    {
        if (! isRealDrag (e)) return;
        drag = grabsEdge ? Drag::edge : e.mods.isShiftDown() ? Drag::copy : Drag::move;
        repaint();
    }

    const auto t = state.axis.toTicks (e.x);
    const auto at = drag == Drag::edge ? std::max<Ticks> (0, workspace.scene.bars().snap (t, e.mods.isAltDown() ? 0 : state.step (workspace.scene.bar()))) : dropFor (t, e.mods.isAltDown());
    if (const auto place = drag == Drag::edge ? betweenNeighbors (at) : at; std::exchange (drop, place) != place) apply (place);
}

void SectionStrip::apply (Ticks at)
{
    const auto held = std::find_if (before.begin(), before.end(), [this] (auto& s) { return s.number == pressed; });
    if (held == before.end()) return;
    const SectionRef section { pressed };
    const bool isHome = (drag == Drag::move && at >= held->start && at <= held->end) || (drag == Drag::edge && at == held->start);
    change.reset();             // back to how it was, which may be all there is to do
    if (isHome) return;

    change.emplace (workspace, drag == Drag::move ? "Move section" : drag == Drag::copy ? "Copy section" : "Move section border");
    const auto position = workspace.session.project().toPosition (at);
    Status done = Ok {};
    if (drag == Drag::move) done = change->update<commands::SectionMove> ({ section, position });
    if (drag == Drag::edge) done = change->update ({ { section, "start", notation::printPosition (position) } });
    if (drag == Drag::copy) if (const auto made = change->update<commands::SectionCopy> ({ section, position, {} }); ! made) done = made.error();
    if (! done) workspace.report (done.error());
}

void SectionStrip::endDrag (bool shouldKeep, int clicks)
{
    if (change && shouldKeep) change->commit();
    change.reset();
    const auto* s = workspace.scene.section (std::exchange (pressed, 0));
    const bool isClick = std::exchange (drag, Drag::none) == Drag::none;
    repaint();
    if (! isClick || ! shouldKeep || clicks != 1 || s == nullptr) return;
    clicked = s->number;
    if (onSelect) onSelect ({ s->start, s->end });
}

const SectionItem* SectionStrip::chosen() const
{
    const auto* s = workspace.scene.section (clicked);
    const auto range = workspace.selection.range();
    return s != nullptr && range && range->start == s->start && range->end == s->end && workspace.selection.clips().empty() ? s : nullptr;
}

/** Its clips stay. Taking them along is in the menu, where it says so. */
void SectionStrip::deleteChosen()
{
    if (const auto* s = chosen()) workspace.perform<commands::SectionDelete> ({ { { s->number } } });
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
    if (const int now = s != nullptr ? s->number : 0; std::exchange (hovered, now) != now) repaint();
}

void SectionStrip::mouseExit (const juce::MouseEvent&)      { if (std::exchange (hovered, 0) != 0) repaint(); }

//==============================================================================
void SectionStrip::add (Ticks at)
{
    const auto start = workspace.scene.bars().snapDown (std::max<Ticks> (0, at), workspace.scene.bar());
    const auto name = "Section " + juce::String (workspace.scene.sectionList().size() + 1);

    if (const auto added = workspace.perform<commands::SectionAdd> ({ name.toStdString(), workspace.session.project().toPosition (start) }))
        rename (added->number);
}

/** The name is typed where it stands. */
void SectionStrip::rename (int section)
{
    const auto* s = workspace.scene.section (section);
    if (s == nullptr) return;
    finishRename (true);
    if (onReveal) onReveal ({ s->start, s->start });

    edited = section;
    editor = std::make_unique<juce::TextEditor>();
    editor->setFont (fontFor (TextStyle::smallStrong));
    editor->setJustification (juce::Justification::centredLeft);
    editor->setBorder ({});
    editor->setIndents (6, 0);
    editor->setText (s->name, false);
    addAndMakeVisible (*editor);
    refresh();
    editor->selectAll();
    editor->grabKeyboardFocus();
    editor->onReturnKey = editor->onFocusLost = [this] { finishRename (true); };
    editor->onEscapeKey = [this] { finishRename (false); };
}

void SectionStrip::finishRename (bool shouldKeep)
{
    if (editor == nullptr) return;
    const auto name = editor->getText().trim();

    // The editor is still on the stack when it reports a key.
    juce::MessageManager::callAsync ([old = std::shared_ptr<juce::TextEditor> (std::move (editor))] {});
    const int section = std::exchange (edited, 0);
    if (const auto* s = workspace.scene.section (section); s != nullptr && shouldKeep && name.isNotEmpty() && name != s->name)
        workspace.setProperty ({ Kind::section, section }, "name", name);
    repaint();
}

void SectionStrip::showMenu (const SectionItem& s, Ticks at)
{
    juce::PopupMenu menu;
    const auto add = [&] (const char* text, Icon icon, std::function<void()> run)
    {
        juce::PopupMenu::Item row { juce::String (text) };
        row.image = iconDrawable (icon, color::text2);
        row.action = std::move (run);
        menu.addItem (std::move (row));
    };

    const int number = s.number;
    const auto& map = workspace.scene.bars();
    const int first = map.barAt (s.start), end = map.barAt (s.end);
    const auto bars = "bars=" + juce::String (first) + ".." + juce::String (end);
    const bool isWholeBars = map.startOf (first) == s.start && map.startOf (end) == s.end;

    addSwatches (menu, s.color, [this, number] (juce::Colour c) { workspace.setProperty ({ Kind::section, number }, "color", "#" + c.toDisplayString (false)); });
    menu.addSeparator();
    add ("Rename", Icon::pencil, [this, number] { rename (number); });
    if (const auto start = map.snap (at, workspace.scene.bar()); start > s.start && start < s.end)
        add (("New section from bar " + juce::String (map.barAt (start))).toRawUTF8(), Icon::plus, [this, start] { this->add (start); });
    add ("Duplicate", Icon::copy, [this, number] { workspace.perform<commands::SectionCopy> ({ { number }, {}, {} }); });
    menu.addSeparator();
    add ("Remove name, keep clips", Icon::cross, [this, number] { workspace.perform<commands::SectionDelete> ({ { { number } } }); });
    if (isWholeBars) add ("Delete with clips", Icon::bin, [this, bars] { workspace.run ("Delete section", "time.delete(" + bars + ")"); });
    menu.showMenuAsync (menuAtPointer().withMinimumWidth (200).withStandardItemHeight (24));
}

Hint SectionStrip::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (drag != Drag::none) return { "To bar " + barText (workspace.scene, drop), { { "Alt", drag == Drag::edge ? "Ignore grid" : "Anywhere on the grid" }, { "Esc", "Cancel" } } };
    const auto* s = sectionAt (p.x);
    if (s == nullptr) return { "Bar " + barText (workspace.scene, state.axis.toTicks (p.x)), { { "Double click", "New section" } } };
    if (isOnEdge (*s, p.x)) return { s->name, { { "Drag", "Move the border, not the clips" } } };
    return { s->name + ", " + lengthText (workspace.scene, s->end - s->start),
             { { "Click", "Select its bars" }, { "Drag", "Move with its clips" }, { "Shift drag", "Copy" }, { "Double click", "Rename" }, { "Delete", "Remove its name" }, { "Right click", "Color and more" } } };
}
}
