#include "BrowserView.h"
#include "audio/FileAnalysis.h"
#include "commands/ProjectFiles.h"
#include "ui/browser/Placing.h"
#include "ui/theme/DeviceLook.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr int rowHeight = 22, indent = 14, chipHeight = 18, rowInset = 4;

juce::ScaledImage dragImage (const juce::String& name)
{
    constexpr double scale = 2;
    const int width = juce::jmin (240, (int) std::ceil (textWidth (name, TextStyle::strong)) + 20);
    juce::Image image (juce::Image::ARGB, (int) (width * scale), (int) (rowHeight * scale), true);
    juce::Graphics g (image);
    g.addTransform (juce::AffineTransform::scale ((float) scale));
    drawRaised (g, juce::Rectangle<int> (width, rowHeight).toFloat(), shade::onFace, size::radiusItem);
    g.setColour (color::ink);
    drawText (g, name, TextStyle::strong, juce::Rectangle<int> (width, rowHeight).reduced (10, 0));
    return { image, scale };
}
}

juce::ScaledImage BrowserView::List::createSnapshotOfRows (const juce::SparseSet<int>& rows, int& x, int& y)
{
    const auto pointer = getMouseXYRelative();
    x = pointer.x + 14;
    y = pointer.y + 10;
    return dragImage (getListBoxModel()->getNameForRow (rows[0]));
}

BrowserView::BrowserView (Workspace& w, Host h)
    : workspace (w), host (std::move (h)), tree (w.session.project().edit().engine, host.state.openBranches), preview (w, host.player, host.state.preview)
{
    setOpaque (true);
    setTitle ("Browser");

    search.setIndents (26, 0);
    search.onTextChange = [this] { queryChanged(); };
    search.onEscapeKey = [this] { if (! stepBack()) list.grabKeyboardFocus(); };
    search.onReturnKey = [this] { hearFirst(); };
    search.addKeyListener (&searchKeys);

    list.setRowHeight (rowHeight);
    list.setColour (juce::ListBox::backgroundColourId, color::panel);
    list.getViewport()->setScrollBarThickness (10);
    addAndMakeVisible (search);
    addAndMakeVisible (list);
    addChildComponent (preview);
    preview.onDrag = [this] (const BrowserItem& item) { beginDrag (item); };

    host.sounds.addListener (this);
    workspace.session.addListener (this);
    readProjectFiles();
    soundsChanged();
}

BrowserView::~BrowserView()
{
    workspace.session.removeListener (this);
    host.sounds.removeListener (this);
    preview.stop();
}

//==============================================================================
/** Keeps the scroll position, and the selection on the same thing although its row moves. */
void BrowserView::changeRows (const std::function<void()>& change)
{
    const auto scroll = list.getViewport()->getViewPositionY();
    const int before = list.getSelectedRow();
    const auto selected = before >= 0 && before < getNumRows() ? std::optional (tree.rows()[(std::size_t) before]) : std::nullopt;
    change();
    list.updateContent();
    list.getViewport()->setViewPosition (0, scroll);
    if (! selected) return;

    int nearest = -1;
    for (int i = 0; i < getNumRows(); ++i)
    {
        const auto& row = tree.rows()[(std::size_t) i];
        if (row.type == selected->type && row.id == selected->id && row.text == selected->text && row.depth == selected->depth
             && (nearest < 0 || std::abs (i - before) < std::abs (nearest - before)))
            nearest = i;
    }

    juce::SparseSet<int> rows;
    if (nearest >= 0) rows.addRange ({ nearest, nearest + 1 });
    list.setSelectedRows (rows, juce::dontSendNotification);
}

void BrowserView::rebuild()
{
    changeRows ([this] { tree.rebuild(); });
    updateChips();
    repaint();
}

void BrowserView::queryChanged()
{
    tree.query.words = search.getText();
    list.deselectAllRows();
    tree.rebuild();
    list.updateContent();
    list.setVerticalPosition (0);
    updateChips();
    resized();
    repaint();
}

void BrowserView::searchFor (const juce::String& text)      
{
    search.setText (text, false);
    queryChanged();
}

void BrowserView::soundsChanged()
{
    changeRows ([this]
    {
        tree.setSounds (host.sounds.index(), host.sounds.folders());
        tree.rebuild();
    });
    updateChips();
    resized();
    repaint();
}

/** Whether files are still there is for the disk to say, so a worker asks. */
void BrowserView::readProjectFiles()
{
    std::vector<juce::File> files;
    for (auto& use : commands::filesUsed (workspace.session.project()))
        if (std::find (files.begin(), files.end(), use.file) == files.end()) files.push_back (use.file);

    if (std::exchange (projectFiles, files) == files) return;

    worker.addJob ([view = SafePointer (this), files]
    {
        const auto missing = (int) std::count_if (files.begin(), files.end(), [] (auto& f) { return ! f.existsAsFile(); });
        juce::MessageManager::callAsync ([view, files, missing]
        {
            if (view == nullptr || view->projectFiles != files) return;
            view->tree.setProjectFiles (files, missing);
            view->rebuild();
        });
    });
}

void BrowserView::addFolder (const juce::File& folder)
{
    auto folders = host.sounds.folders();
    if (std::any_of (folders.begin(), folders.end(), [&] (auto& f) { return f.file == folder; })) return workspace.report ({ folder.getFileName().toStdString() + " is in the browser already" });
    folders.push_back ({ folder });
    host.sounds.setFolders (std::move (folders));
}

//==============================================================================
/** The ones in use come first and stay, so that they can be switched off again. */
void BrowserView::updateChips()
{
    chips.clear();

    const auto add = [this] (const juce::String& text, bool isOn, std::function<void()> toggle)
    {
        auto& chip = *chips.emplace_back (std::make_unique<Button> (text, Icon::none, text, Button::Face::solid));
        chip.setToggleState (isOn, juce::dontSendNotification);
        chip.setTooltip (isOn ? "Show all again" : "Show only these");
        addChildComponent (chip);

        // Later, because this deletes the chip.
        chip.onClick = [view = SafePointer (this), toggle = std::move (toggle)] { juce::MessageManager::callAsync ([view, toggle] { if (view != nullptr) { toggle(); view->queryChanged(); } }); };
    };

    auto& q = tree.query;
    const auto nameOf = [] (const std::string& type)
    {
        if (type == "loop") return juce::String ("Loops");
        for (auto& t : library::soundTypes()) if (type == t.id) return juce::String (t.plural);
        return toJuce (type);
    };

    if (! q.type.empty())   add (nameOf (q.type), true, [&q] { q.type.clear(); });
    if (q.tempo)            add (juce::String (juce::roundToInt (q.tempo->getStart() + q.tempo->getLength() / 2)) + " BPM", true, [&q] { q.tempo.reset(); });
    if (q.key)              add (q.key->shortName(), true, [&q] { q.key.reset(); });

    const auto& common = tree.suggestions();
    for (std::size_t i = 0; i < 3; ++i)
    {
        if (q.type.empty() && i < common.types.size())  add (nameOf (common.types[i]), false, [&q, type = common.types[i]] { q.type = type; });
        if (! q.tempo && i < common.tempos.size())      add (juce::String (common.tempos[i]) + " BPM", false, [&q, tempo = common.tempos[i]] { q.tempo = juce::Range<double> (tempo - 0.5, tempo + 0.5); });
        if (! q.key && i < common.keys.size())          add (common.keys[i].shortName(), false, [&q, key = common.keys[i]] { q.key = key; });
    }

    layoutChips();
}

/** One line of them; those that don't fit are left out. */
void BrowserView::layoutChips()
{
    int x = searchArea().getX();
    for (auto& chip : chips)
    {
        const int width = chip->idealWidth() - 4;
        chip->setBounds (x, searchArea().getBottom() + 7, width, chipHeight);
        chip->setVisible (x + width <= searchArea().getRight());
        if (chip->isVisible()) x += width + size::gap;
    }
}

void BrowserView::resized()
{
    search.setBounds (searchArea());
    layoutChips();
    auto area = getLocalBounds().withTop (searchArea().getBottom() + 7 + (chips.empty() ? 0 : chipHeight + 7));
    if (tree.searchedInstead().isNotEmpty() || (! tree.query.isEmpty() && tree.rows().empty())) area.removeFromTop (36);
    if (preview.isVisible()) preview.setBounds (area.removeFromBottom (PreviewStrip::height));
    list.setBounds (area.withTrimmedTop (1));
}

void BrowserView::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    const int top = searchArea().getBottom() + 7 + (chips.empty() ? 0 : chipHeight + 7);

    const auto wanted = "Nothing for '" + tree.query.words.trim() + "'";
    const auto note = juce::Rectangle<int> (10, top + 2, getWidth() - 20, 32);
    g.setColour (color::text2);

    if (tree.searchedInstead().isNotEmpty())
    {
        drawText (g, wanted, TextStyle::body, note.withHeight (16));
        drawText (g, "Showing '" + tree.searchedInstead() + "'", TextStyle::body, note.withTrimmedTop (16));
    }
    else if (! tree.query.isEmpty() && tree.rows().empty())
    {
        drawText (g, tree.query.words.trim().isEmpty() ? juce::String ("No sound has all of these") : wanted, TextStyle::body, note);
    }
}

void BrowserView::paintOverChildren (juce::Graphics& g)
{
    g.setColour (color::text2);
    drawIcon (g, Icon::search, searchArea().removeFromLeft (28).toFloat(), 13.0f);
}

//==============================================================================
void BrowserView::paintListBoxItem (int number, juce::Graphics& g, int width, int height, bool isSelected)
{
    if (number < 0 || number >= getNumRows()) return;
    const auto& row = tree.rows()[(std::size_t) number];
    const auto plate = juce::Rectangle<int> (width, height).reduced (rowInset, 0).withTrimmedBottom (1);
    auto area = plate.reduced (4, 0);
    if (row.type == BrowserRow::Type::gap) return;

    if (row.type == BrowserRow::Type::missing)
    {
        drawRaised (g, plate.toFloat(), shade::face, size::radiusItem);
        drawDot (g, area.removeFromLeft (12).toFloat().getCentre(), 6.0f, color::mute);
        area.removeFromLeft (4);
        g.setColour (color::mute);
        drawText (g, "Locate", TextStyle::strong, area.removeFromRight (48), juce::Justification::centredRight);
        g.setColour (color::text);
        return drawText (g, row.text, TextStyle::body, area);
    }

    if (isSelected) drawRaised (g, plate.toFloat(), shade::row, size::radiusItem);

    area.removeFromLeft (row.depth * indent);
    const auto arrow = area.removeFromLeft (14).toFloat();
    const bool isItem = row.type == BrowserRow::Type::item;

    if (row.type == BrowserRow::Type::heading)
    {
        g.setColour (color::text3);
        return drawText (g, row.text, TextStyle::small, area.withTrimmedTop (4));
    }

    if (row.type == BrowserRow::Type::branch)
    {
        g.setColour (isSelected ? color::text2 : color::text3);
        drawIcon (g, row.isOpen ? Icon::chevronDown : Icon::chevronRight, arrow, 12.0f);
    }

    if (row.icon != Icon::none)
    {
        g.setColour (isItem && ! isSelected ? color::text3 : color::text2);
        const auto place = area.removeFromLeft (18).toFloat();
        if (row.device != nullptr)
        {
            // Devices and their presets are known by the device's own sign.
            const auto& look = DeviceLook::of (row.device->id);
            g.setColour (look.accent);
            drawGlyph (g, look.glyph, place.getCentre(), 13.0f);
        }
        else drawIcon (g, row.icon, place, 13.0f);
        area.removeFromLeft (4);
    }

    if (row.detail.isNotEmpty())
    {
        g.setColour (isSelected ? color::text2 : color::text3);
        const int width = juce::jmin (area.getWidth() / 2 - 8, (int) std::ceil (textWidth (row.detail, TextStyle::small)) + 2);     // the name matters more
        drawText (g, row.detail, TextStyle::small, area.removeFromRight (width), juce::Justification::centredRight);
        area.removeFromRight (6);
    }

    g.setColour (row.type == BrowserRow::Type::note ? (isSelected ? color::text2 : color::text3) : isSelected || ! isItem ? color::text : color::text2);
    drawText (g, row.text, TextStyle::body, area);
}

/** What divides the list takes its own clicks, so that they don't select it. */
juce::Component* BrowserView::refreshComponentForRow (int number, bool, juce::Component* existing)
{
    const bool isDivider = number >= 0 && number < getNumRows() && tree.rows()[(std::size_t) number].isDivider();
    if (isDivider) return existing != nullptr ? existing : new juce::Component();
    delete existing;
    return nullptr;
}

juce::String BrowserView::getTooltipForRow (int number)
{
    if (number < 0 || number >= getNumRows()) return {};
    const auto& row = tree.rows()[(std::size_t) number];
    if (row.sound != nullptr) return row.sound->path;
    if (row.file != juce::File()) return row.file.getFullPathName();
    if (row.preset != nullptr) return row.preset->missing.isNotEmpty() ? row.preset->missing : toJuce (row.preset->preset.category) + (row.preset->detail.isNotEmpty() ? ": " + row.preset->detail : juce::String());
    return row.device != nullptr ? juce::String::fromUTF8 (row.device->description.data(), (int) row.device->description.size()) : juce::String();
}

juce::String BrowserView::getNameForRow (int number)
{
    return number >= 0 && number < getNumRows() ? tree.rows()[(std::size_t) number].text : juce::String();
}

bool BrowserView::pressInSearch (const juce::KeyPress& key)
{
    if (key != juce::KeyPress::downKey) return false;
    hearFirst();
    return true;
}

//==============================================================================
/** From the search field to what was found. */
void BrowserView::hearFirst()
{
    list.grabKeyboardFocus();
    for (int i = 0; i < getNumRows(); ++i) if (tree.itemAt (i)) return list.selectRow (i);
}

void BrowserView::open (int number)
{
    const auto row = tree.rows()[(std::size_t) number];

    switch (row.type)
    {
        case BrowserRow::Type::branch:  changeRows ([&] { tree.toggle (row); }); list.repaint(); break;
        case BrowserRow::Type::action:  if (host.chooseFolder) host.chooseFolder ([view = SafePointer (this)] (const juce::File& folder) { if (view != nullptr) view->addFolder (folder); }); break;
        case BrowserRow::Type::missing: if (host.locateMissing) host.locateMissing(); break;
        case BrowserRow::Type::item:
        case BrowserRow::Type::note:
        case BrowserRow::Type::heading:
        case BrowserRow::Type::gap:     break;
    }
}

void BrowserView::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    const bool isNew = std::exchange (wasJustSelected, false);
    if (row >= getNumRows()) return;
    if (e.mods.isPopupMenu()) return showMenu (row);

    // Clicking a sound again plays it again.
    if (tree.itemAt (row)) { if (! isNew) hear (row); }
    else open (row);
}

void BrowserView::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (tree.itemAt (row)) place (row);
}

void BrowserView::selectedRowsChanged (int row)
{
    // The arrow keys step over what divides the list, in the direction they came from.
    const int before = std::exchange (lastSelected, row);
    if (row >= 0 && row < getNumRows() && tree.rows()[(std::size_t) row].isDivider()) return list.selectRow (row < before ? row - 1 : row + 1);

    wasJustSelected = true;
    showPreview (hear (list.getSelectedRow()));
}

/** Plays a sound or preset. False for anything else. */
bool BrowserView::hear (int row)
{
    const auto item = tree.itemAt (row);
    if (! item || item->kind == BrowserItem::Kind::device) return false;
    const auto* entry = tree.rows()[(std::size_t) row].preset;
    preview.audition (*item, entry != nullptr ? std::make_shared<const presets::Preset> (entry->preset) : nullptr, entry != nullptr ? entry->missing : juce::String());
    return true;
}

void BrowserView::showPreview (bool shouldShow)
{
    if (! shouldShow) preview.stop();
    if (preview.isVisible() == shouldShow) return;
    preview.setVisible (shouldShow);
    resized();
    if (shouldShow) list.scrollToEnsureRowIsOnscreen (list.getSelectedRow());
}

void BrowserView::returnKeyPressed (int row)
{
    if (tree.itemAt (row)) place (row);
    else if (row >= 0 && row < getNumRows()) open (row);
}

bool BrowserView::keyPressed (const juce::KeyPress& key)
{
    const int number = list.getSelectedRow();
    if (number < 0 || number >= getNumRows() || (key != juce::KeyPress::rightKey && key != juce::KeyPress::leftKey)) return false;
    const auto row = tree.rows()[(std::size_t) number];

    if (row.type == BrowserRow::Type::branch && row.isOpen == (key == juce::KeyPress::leftKey)) { open (number); return true; }

    if (key == juce::KeyPress::leftKey)
        for (int i = number; --i >= 0;)
            if (tree.rows()[(std::size_t) i].depth < row.depth) { list.selectRow (i); break; }

    return true;
}

bool BrowserView::stepBack()
{
    if (search.isEmpty() && tree.query.isEmpty()) return false;
    tree.query = {};
    search.setText ({}, false);
    queryChanged();
    return true;
}

//==============================================================================
std::optional<BrowserItem> BrowserView::itemAt (int row) const
{
    auto item = tree.itemAt (row);
    if (item && item->kind == BrowserItem::Kind::sound) item->isSynced = preview.isSynced();
    return item;
}

/** The same as dropping it on the current track's header, except that loops go on the timeline. */
void BrowserView::place (int row)
{
    const auto item = itemAt (row);
    if (! item) return;
    preview.stop();
    if (const auto* entry = tree.rows()[(std::size_t) row].preset; entry != nullptr && entry->missing.isNotEmpty())
        return workspace.report ({ entry->missing.toStdString() });

    const int track = workspace.selection.track();
    const auto* t = workspace.scene.track (track);
    const bool isLoop = item->kind == BrowserItem::Kind::sound && item->facts.isLoop;
    const auto at = workspace.scene.bars().snapDown (workspace.transport.position(), workspace.scene.bar());
    const auto script = isLoop ? placing::asClips (workspace, t != nullptr && ! t->isGroup ? track : 0, at, { *item })
                      : t != nullptr ? placing::onTrack (workspace, track, { *item }) : placing::onNewTracks (workspace, { *item });

    if (script) placing::run (workspace, "Add " + item->name, *script);
    else        workspace.report ({ "choose a track for the effect first" });
}

juce::var BrowserView::getDragSourceDescription (const juce::SparseSet<int>& selected)
{
    const auto item = selected.isEmpty() ? std::nullopt : itemAt (selected[0]);
    if (item && item->isSynced) audio::analyzeSoon (item->file);
    return item ? juce::var (new DraggedItems ({ *item })) : juce::var();
}

void BrowserView::beginDrag (const BrowserItem& item)
{
    if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
        container->startDragging (juce::var (new DraggedItems ({ item })), &preview, dragImage (item.name), true);
}

void BrowserView::showMenu (int number)
{
    const auto row = tree.rows()[(std::size_t) number];
    juce::PopupMenu menu;
    if (tree.itemAt (number)) menu.addItem ("Add to current track", [this, number] { place (number); });

    const auto file = row.sound != nullptr ? row.sound->file() : row.file;
    if (file != juce::File()) menu.addItem ("Show in folder", [file] { file.revealToUser(); });

    auto folders = host.sounds.folders();
    const auto folder = std::find_if (folders.begin(), folders.end(), [&] (auto& f) { return row.type == BrowserRow::Type::branch && f.file == row.file; });

    if (folder != folders.end())
    {
        const auto place = folder - folders.begin();
        menu.addSeparator();
        menu.addItem ("Let agents use these sounds", true, folder->mayAgentsUse, [this, folders, place] () mutable { folders[(std::size_t) place].mayAgentsUse ^= true; host.sounds.setFolders (std::move (folders)); });
        menu.addItem ("Read again", [this] { host.sounds.readAgain(); });
        menu.addItem ("Remove from browser", [this, folders, place] () mutable { folders.erase (folders.begin() + place); host.sounds.setFolders (std::move (folders)); });
    }

    if (menu.getNumItems() > 0) menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24).withDeletionCheck (*this));
}
}
