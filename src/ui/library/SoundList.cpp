#include "SoundList.h"
#include "ui/library/DropGuide.h"
#include "ui/support/PointerMenu.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
namespace
{
constexpr int rowInset = 4, indent = 14, starWidth = 20, numMadeAhead = 6;
using Type = SoundRow::Type;
}

juce::ScaledImage SoundList::List::createSnapshotOfRows (const juce::SparseSet<int>&, int& x, int& y)
{
    x = y = 0;
    return emptyDragImage();
}

SoundList::SoundList (Previews& p, library::KeptSounds& k, SoundRows& r) : previews (p), kept (k), rows (r)
{
    list.setRowHeight (rowHeight);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list.getViewport()->setScrollBarThickness (10);
    list.setTitle ("Sounds");
    list.addMouseListener (this, true);
    addAndMakeVisible (list);
    kept.addListener (this);
}

SoundList::~SoundList()                 { kept.removeListener (this); }

//==============================================================================
void SoundList::start()
{
    onList();
    lastSelected = -1;
    list.deselectAllRows();
    list.updateContent();
    list.setVerticalPosition (0);
    list.repaint();
    previews.prepare (rows.around (-1, numMadeAhead));
}

void SoundList::update()
{
    const auto scroll = list.getViewport()->getViewPositionY();
    const auto chosen = rowAt (list.getSelectedRow());
    const int before = list.getSelectedRow();
    onList();
    list.updateContent();
    list.getViewport()->setViewPosition (0, scroll);
    list.repaint();
    if (! chosen) return;

    const int now = nearest (*chosen, before);
    juce::SparseSet<int> selected;
    if (now >= 0) selected.addRange ({ now, now + 1 });
    list.setSelectedRows (selected, juce::dontSendNotification);
    lastSelected = now;
}

/** Favorites and recent sounds come first, so what is added there would push the row that was just used away from
    the pointer. */
void SoundList::keptSoundsChanged()
{
    auto& view = *list.getViewport();
    const int before = view.getViewPositionY() / rowHeight;
    const auto top = rowAt (before);
    update();
    if (const int now = top ? nearest (*top, before) : -1; now >= 0)
        view.setViewPosition (0, view.getViewPositionY() + (now - before) * rowHeight);
}

std::optional<SoundRow> SoundList::rowAt (int number) const
{
    return number >= 0 && number < (int) rows.rows().size() ? std::optional (rows.rows()[(std::size_t) number]) : std::nullopt;
}

int SoundList::nearest (const SoundRow& wanted, int before) const
{
    int found = -1;
    for (int i = 0; i < (int) rows.rows().size(); ++i)
    {
        const auto& row = rows.rows()[(std::size_t) i];
        const bool isSame = row.type == wanted.type && row.id == wanted.id && row.text == wanted.text && row.item.id() == wanted.item.id();
        if (isSame && (found < 0 || std::abs (i - before) < std::abs (found - before))) found = i;
    }
    return found;
}

bool SoundList::choose (const std::string& id, bool shouldHear)
{
    for (int i = 0; i < getNumRows(); ++i)
        if (const auto* item = rows.itemAt (i); item != nullptr && (id.empty() || item->id() == id))
        {
            const juce::ScopedValueSetter<bool> quiet (isSilent, ! shouldHear);
            list.selectRow (i);
            return true;
        }

    return false;
}

bool SoundList::chooseFirst (bool shouldHear)
{
    const bool isThere = choose ({}, shouldHear);
    isUnheard = isThere && ! shouldHear;
    return isThere;
}

void SoundList::step (int by)
{
    if (by > 0 && std::exchange (isUnheard, false)) return hear();
    int row = list.getSelectedRow() + by;
    while (row >= 0 && row < getNumRows() && rows.rows()[(std::size_t) row].isDivider()) row += by;
    if (row >= 0 && row < getNumRows()) list.selectRow (row);
}

void SoundList::hear()                              { if (const auto* item = chosen()) previews.play (*item); }

bool SoundList::canHear() const                     { const auto* item = chosen(); return item != nullptr && (item->kind != LibraryItem::Kind::catalog || item->entry.canHear); }

void SoundList::addChosen (bool shouldStay)
{
    if (const auto* item = chosen(); item != nullptr && onAdd) onAdd (LibraryItem (*item), shouldStay);
}

void SoundList::toggleFavorite (const LibraryItem& item)
{
    const auto id = item.id();
    kept.setFavorite (id, ! kept.isFavorite (id));
}

//==============================================================================
bool SoundList::press (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const int row = list.getSelectedRow(), code = key.getKeyCode();
    if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown()) return false;

    if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
    {
        step (code == juce::KeyPress::upKey ? -1 : 1);
        return true;
    }

    if (code == juce::KeyPress::returnKey)
    {
        if (rows.itemAt (row) != nullptr) addChosen (mods.isShiftDown());
        else if (row >= 0) open (row);
        return true;
    }

    if (row >= 0 && row < getNumRows() && (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey))
    {
        const auto& at = rows.rows()[(std::size_t) row];
        const bool isLeft = code == juce::KeyPress::leftKey;
        if (at.type == Type::branch && at.isOpen == isLeft) { open (row); return true; }

        if (isLeft && at.depth > 0)
        {
            for (int i = row; --i >= 0;) if (rows.rows()[(std::size_t) i].depth < at.depth && ! rows.rows()[(std::size_t) i].isDivider()) { list.selectRow (i); break; }
            return true;
        }

        return false;
    }

    // Letters are the start of a search. Space is left to whoever plays the song.
    const auto typed = key.getTextCharacter();
    if (onType && typed > ' ' && typed != 127) { onType (typed); return true; }
    return false;
}

void SoundList::open (int number)
{
    const auto row = rows.rows()[(std::size_t) number];

    if (row.type == Type::branch)
    {
        rows.toggle (number);
        update();
        if (! row.isOpen) previews.prepare (rows.around (number, numMadeAhead));
    }
    else if (onAction && (row.type == Type::action || row.type == Type::missing)) onAction (row);
}

void SoundList::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    const bool isNew = std::exchange (wasJustSelected, false);
    if (row >= getNumRows()) return;
    const auto* item = rows.itemAt (row);
    const int width = list.getVisibleRowWidth();

    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu menu;
        if (item != nullptr)
        {
            menu.addItem (addWord, onAdd != nullptr, false, [this] { addChosen (false); });
            menu.addItem (kept.isFavorite (item->id()) ? "Remove from favorites" : "Add to favorites", [this, copy = *item] { toggleFavorite (copy); });
            if (item->file != juce::File()) menu.addItem ("Show in folder", [file = item->file] { file.revealToUser(); });
        }
        if (onMenu) onMenu (rows.rows()[(std::size_t) row], menu);
        if (menu.getNumItems() > 0) menu.showMenuAsync (menuAtPointer().withMinimumWidth (180).withStandardItemHeight (24).withDeletionCheck (*this));
        return;
    }

    if (item == nullptr) { if (e.getNumberOfClicks() % 2 == 1) open (row); return; }        // a double click opens it, not more
    if (starArea (width).contains (e.getPosition())) return toggleFavorite (LibraryItem (*item));
    if (onAdd && addArea (width).contains (e.getPosition())) return addChosen (e.mods.isShiftDown());
    if (! isNew) hear();            // clicking a sound again plays it again
}

void SoundList::listBoxItemDoubleClicked (int row, const juce::MouseEvent& e)
{
    const int width = list.getVisibleRowWidth();
    if (rows.itemAt (row) != nullptr && ! starArea (width).contains (e.getPosition()) && ! addArea (width).contains (e.getPosition())) addChosen (e.mods.isShiftDown());
}

void SoundList::selectedRowsChanged (int row)
{
    const int before = std::exchange (lastSelected, row);
    isUnheard = false;
    if (row >= 0 && row < getNumRows() && rows.rows()[(std::size_t) row].isDivider())
    {
        // Page keys may land on what divides the list.
        const int next = row < before ? row - 1 : row + 1;
        if (next >= 0 && next < getNumRows()) list.selectRow (next);
        return;
    }

    wasJustSelected = true;
    const auto* item = rows.itemAt (row);
    const bool isOnButton = item != nullptr && hovered == row && juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()
                             && list.getRowPosition (row, true).withLeft (addArea (list.getVisibleRowWidth()).getX()).contains (list.getMouseXYRelative());
    if (item != nullptr && ! isSilent && ! isOnButton) previews.play (*item);
    if (item == nullptr) previews.stop();
    if (onChoose) onChoose (item);
    previews.prepare (rows.around (row, numMadeAhead));
}

//==============================================================================
int SoundList::addWidth() const                                 { return onAdd ? (int) std::ceil (textWidth (addWord, TextStyle::smallStrong)) + 28 : 0; }
juce::Rectangle<int> SoundList::addArea (int width) const       { return { width - rowInset - 2 - addWidth(), 2, addWidth(), rowHeight - 5 }; }
juce::Rectangle<int> SoundList::starArea (int width) const      { return { addArea (width).getX() - starWidth, 0, starWidth, rowHeight }; }

void SoundList::setHovered (int row)
{
    const int before = std::exchange (hovered, row);
    if (before == row) return;
    for (int r : { before, row }) if (r >= 0) list.repaintRow (r);
}

void SoundList::mouseMove (const juce::MouseEvent& e)
{
    const auto p = e.getEventRelativeTo (&list).getPosition();
    setHovered (p.x < list.getVisibleRowWidth() ? list.getRowContainingPosition (p.x, p.y) : -1);
}

void SoundList::paintListBoxItem (int number, juce::Graphics& g, int width, int height, bool isSelected)
{
    if (number < 0 || number >= getNumRows()) return;
    const auto& row = rows.rows()[(std::size_t) number];
    const bool isItem = row.type == Type::item, isOver = number == hovered && ! row.isDivider();
    const auto plate = juce::Rectangle<int> (width, height).reduced (rowInset, 0).withTrimmedBottom (1);
    auto area = plate.reduced (6, 0);

    if (row.isDivider())
    {
        g.setColour (row.type == Type::heading ? color::text2 : color::text3);
        area.removeFromLeft (row.depth * indent);
        return drawText (g, row.text, row.type == Type::heading ? TextStyle::smallStrong : TextStyle::small, area.withTrimmedTop (4));
    }

    if (isSelected) drawRaised (g, plate.toFloat(), shade::row, size::radiusItem);
    else if (isOver) fillRounded (g, plate.toFloat(), color::raised, size::radiusItem);

    if (row.type == Type::missing)
    {
        drawDot (g, area.removeFromLeft (12).toFloat().getCentre(), 6.0f, color::mute);
        g.setColour (color::mute);
        drawText (g, "Locate", TextStyle::strong, area.removeFromRight (48), juce::Justification::centredRight);
        g.setColour (color::text);
        return drawText (g, row.text, TextStyle::body, area.withTrimmedLeft (4));
    }

    area.removeFromLeft (row.depth * indent);
    if (row.type == Type::branch)
    {
        g.setColour (color::text3);
        drawIcon (g, row.isOpen ? Icon::chevronDown : Icon::chevronRight, area.removeFromLeft (12).toFloat(), 12.0f);
        area.removeFromLeft (4);
    }

    if (row.icon != Icon::none)
    {
        const auto sign = area.removeFromLeft (16).toFloat();
        g.setColour (row.color.isTransparent() ? color::text2 : row.color);
        if (row.glyph != nullptr) drawGlyph (g, row.glyph, sign.getCentre(), 14.0f); else drawIcon (g, row.icon, sign, 14.0f);
        area.removeFromLeft (6);
    }

    if (isItem && (isOver || isSelected || row.isFavorite))
    {
        const auto star = starArea (width);
        g.setColour (row.isFavorite ? juce::Colour (0xffd8b353) : color::text3);
        if (isOver || isSelected)
        {
            drawIcon (g, Icon::star, star.toFloat(), 12.0f, row.isFavorite);
            if (onAdd)
            {
                const auto button = addArea (width);
                drawRaised (g, button.toFloat(), shade::onFace, size::radiusItem);
                g.setColour (color::ink);
                const bool isNew = addWord == "Add";
                if (isNew) drawIcon (g, Icon::plus, button.withWidth (18).toFloat(), 11.0f);
                drawText (g, addWord, TextStyle::smallStrong, button.withTrimmedLeft (isNew ? 18 : 0), isNew ? juce::Justification::centredLeft : juce::Justification::centred);
            }
            area.setRight (star.getX());
        }
        else drawIcon (g, Icon::star, area.removeFromRight (16).toFloat(), 11.0f, true);
    }

    // The name matters more than what is said about it.
    g.setColour (row.type == Type::action ? color::text : isItem && ! isSelected && ! isOver ? color::text.withAlpha (0.9f) : color::text);
    const int nameWidth = (int) std::ceil (textWidth (row.text, TextStyle::body)) + 2;
    const int fullWidth = (int) std::ceil (textWidth (row.detail, TextStyle::small)) + 2;
    const int detailWidth = juce::jmin (area.getWidth() - nameWidth - 10, fullWidth);
    drawText (g, row.text, TextStyle::body, area.withWidth (juce::jmin (area.getWidth(), nameWidth)));
    if (detailWidth < 24 && row.detail.length() > 4) return;
    if (row.glyph != nullptr && detailWidth < fullWidth) return;        // half a sentence says nothing; the whole one is below the list
    g.setColour (isSelected || isOver ? color::text2 : color::text3);
    drawText (g, row.detail, TextStyle::small, area.removeFromRight (juce::jmax (0, detailWidth)), juce::Justification::centredRight);
}

/** What divides the list takes its own clicks, so that they don't select it. */
juce::Component* SoundList::refreshComponentForRow (int number, bool, juce::Component* existing)
{
    const bool isDivider = number >= 0 && number < getNumRows() && rows.rows()[(std::size_t) number].isDivider();
    if (isDivider) return existing != nullptr ? existing : new juce::Component();
    delete existing;
    return nullptr;
}

juce::var SoundList::getDragSourceDescription (const juce::SparseSet<int>& selected)
{
    const auto* item = selected.isEmpty() ? nullptr : rows.itemAt (selected[0]);
    if (item == nullptr) return {};
    auto dragged = *item;
    if (onDrag && ! onDrag (dragged)) return {};
    return new DraggedItems ({ std::move (dragged) });
}

juce::String SoundList::getNameForRow (int row)
{
    return row >= 0 && row < getNumRows() ? rows.rows()[(std::size_t) row].text : juce::String();
}

juce::String SoundList::getTooltipForRow (int number)
{
    if (number < 0 || number >= getNumRows()) return {};
    const auto& row = rows.rows()[(std::size_t) number];
    if (row.item.file != juce::File()) return row.item.file.getFullPathName();
    return row.folder != juce::File() ? row.folder.getFullPathName() : juce::String();
}

Hint SoundList::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int number = list.getRowContainingPosition (p.x, p.y);
    if (number < 0 || number >= getNumRows() || rows.rows()[(std::size_t) number].isDivider()) return {};
    const auto& row = rows.rows()[(std::size_t) number];
    if (row.type != Type::item) return { row.text, { { "Click", row.type == Type::branch ? (row.isOpen ? "Close" : "Open") : "Go" } } };
    const auto isPlugin = row.item.kind == LibraryItem::Kind::catalog && ! row.item.entry.canHear;
    return { row.text, { { "Click", isPlugin ? "Select" : "Hear" }, { "Double click", addWord }, { "Drag", "Place it" } } };
}
}
