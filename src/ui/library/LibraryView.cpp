#include "LibraryView.h"
#include "commands/PluginLibraryCommands.h"
#include "ui/devices/plugins/PluginSearchMenu.h"
#include "commands/ProjectFiles.h"
#include "ui/library/Adding.h"
#include "ui/library/DropGuide.h"
#include "ui/library/Placing.h"
#include "ui/support/WindowServices.h"
#include "ui/theme/Icons.h"

namespace daw::ui
{
namespace
{
constexpr int chipHeight = 18;
using Page = SoundRows::Page;
}

LibraryView::LibraryView (Workspace& w, Host h)
    : workspace (w), host (std::move (h)), previews (w, host.player, host.phrases, host.state.preview), rows (host.kept, host.state.openBranches),
      pages ("Page", { { Icon::none, "Sounds", "Sounds", {} }, { Icon::none, "Samples", "Your samples and loops", {} }, { Icon::none, "Effects", "Effects", {} }, { Icon::none, "Project", "What this song uses", {} } }),
      list (previews, host.kept, rows), bar (w, previews)
{
    setOpaque (true);
    setTitle ("Library");
    pages.setQuiet (true);
    pages.onChange = [this] (int page) { rows.query.place.clear(); rows.query.page = (Page) page; queryChanged(); };

    search.setIndents (26, 0);
    search.onTextChange = [this] { rows.query.files.words = search.getText(); queryChanged(); };
    search.onEscapeKey = [this] { if (! stepBack()) list.takeKeyboard(); };
    search.onReturnKey = [this] { list.takeKeyboard(); list.chooseFirst(); };
    search.addKeyListener (&searchKeys);

    list.onList = [this] { rows.listAsTree(); };
    list.onChoose = [this] (const LibraryItem* item) { showPreview (item); };
    list.onAdd = [this] (const LibraryItem& item, bool shouldStay) { place (item, shouldStay); };
    list.onAction = [this] (const SoundRow& row) { act (row); };
    list.onMenu = [this] (const SoundRow& row, juce::PopupMenu& menu) { addToMenu (row, menu); };
    list.onDrag = [this] (LibraryItem& item)
    {
        item.isSynced = previews.isSynced();
        return true;
    };

    bar.onDrag = [this] (LibraryItem item)
    {
        item.isSynced = previews.isSynced();
        servicesOf (*this).startDrag (new DraggedItems ({ std::move (item) }), bar, emptyDragImage());
    };

    for (auto* c : std::initializer_list<juce::Component*> { &pages, &search, &list }) addAndMakeVisible (c);
    addChildComponent (bar);
    host.sounds.addListener (this);
    workspace.session.addListener (this);
    workspace.addListener (this);
    rows.setSounds (host.sounds.index(), host.sounds.folders());
    queryChanged();
    readProjectFiles();
}

LibraryView::~LibraryView()
{
    workspace.removeListener (this);
    workspace.session.removeListener (this);
    host.sounds.removeListener (this);
}

//==============================================================================
void LibraryView::show (Page page)
{
    pages.setSelected ((int) page);
    rows.query.page = page;
    queryChanged();
}

void LibraryView::relist()
{
    list.update();
    updateChips();
    repaint();
}

void LibraryView::queryChanged()
{
    list.start();
    updateChips();
    repaint();
}

void LibraryView::searchFor (const juce::String& text)
{
    search.setText (text, false);
    rows.query.files.words = text;
    queryChanged();
}

void LibraryView::soundsChanged()
{
    rows.setSounds (host.sounds.index(), host.sounds.folders());
    relist();
}

void LibraryView::pluginsChanged()
{
    if (pluginStatus (workspace).isEmpty()) relist();
}

/** Whether files are still there is for the disk to say, so a worker asks. */
void LibraryView::readProjectFiles()
{
    std::vector<juce::File> files;
    for (auto& use : commands::filesUsed (workspace.session.project()))
        if (std::ranges::find (files, use.file) == files.end()) files.push_back (use.file);
    if (std::exchange (projectFiles, files) == files) return;

    worker.addJob ([view = SafePointer (this), files]
    {
        const auto missing = (int) std::ranges::count_if (files, [] (auto& f) { return ! f.existsAsFile(); });
        juce::MessageManager::callAsync ([view, files, missing]
        {
            if (view == nullptr || view->projectFiles != files) return;
            view->rows.setProjectFiles (files, missing);
            view->relist();
        });
    });
}

void LibraryView::addFolder (const juce::File& folder)
{
    if (! host.addFolder (folder)) return workspace.report ({ folder.getFileName().toStdString() + " is in the library already" });
    host.state.openBranches.insert ("folders/" + folder.getFullPathName());
    show (Page::samples);
}

//==============================================================================
/** What narrows the files. The ones in use come first and stay, so that they can be switched off again. */
void LibraryView::updateChips()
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

    if (rows.query.page == Page::samples)
    {
        auto& q = rows.query.files;
        const auto nameOf = [] (const std::string& type)
        {
            if (type == "loop") return juce::String ("Loops");
            for (auto& t : library::soundTypes()) if (type == t.id) return juce::String (t.plural);
            return toJuce (type);
        };

        if (! q.type.empty())   add (nameOf (q.type), true, [&q] { q.type.clear(); });
        if (q.tempo)            add (juce::String (juce::roundToInt (q.tempo->getStart() + q.tempo->getLength() / 2)) + " BPM", true, [&q] { q.tempo.reset(); });
        if (q.key)              add (q.key->shortName(), true, [&q] { q.key.reset(); });

        const auto& common = rows.suggestions();
        for (std::size_t i = 0; i < 3; ++i)
        {
            if (q.type.empty() && i < common.types.size())  add (nameOf (common.types[i]), false, [&q, type = common.types[i]] { q.type = type; });
            if (! q.tempo && i < common.tempos.size())      add (juce::String (common.tempos[i]) + " BPM", false, [&q, tempo = common.tempos[i]] { q.tempo = juce::Range<double> (tempo - 0.5, tempo + 0.5); });
            if (! q.key && i < common.keys.size())          add (common.keys[i].shortName(), false, [&q, key = common.keys[i]] { q.key = key; });
        }
    }

    resized();
}

int LibraryView::listTop() const        { return searchArea().getBottom() + 7 + (chips.empty() ? 0 : chipHeight + 7); }

void LibraryView::resized()
{
    pages.setBounds (8, 8, getWidth() - 16, size::controlHeight);
    search.setBounds (searchArea());

    // One line of chips; those that don't fit are left out.
    int x = searchArea().getX();
    for (auto& chip : chips)
    {
        const int width = chip->idealWidth() - 4;
        chip->setBounds (x, searchArea().getBottom() + 7, width, chipHeight);
        chip->setVisible (x + width <= searchArea().getRight());
        if (chip->isVisible()) x += width + size::gap;
    }

    auto area = getLocalBounds().withTop (listTop());
    if (bar.isVisible()) bar.setBounds (area.removeFromBottom (PreviewBar::height));
    list.setBounds (area);
}

void LibraryView::paint (juce::Graphics& g)     { g.fillAll (color::panel); }

void LibraryView::paintOverChildren (juce::Graphics& g)
{
    g.setColour (color::text2);
    drawIcon (g, Icon::search, searchArea().removeFromLeft (28).toFloat(), 13.0f);
}

bool LibraryView::pressInSearch (const juce::KeyPress& key)
{
    if (key != juce::KeyPress::downKey) return false;
    list.takeKeyboard();
    list.chooseFirst();
    return true;
}

bool LibraryView::stepBack()
{
    if (search.isEmpty() && ! rows.query.isNarrowed()) return false;
    rows.query.files = {};
    search.setText ({}, false);
    queryChanged();
    return true;
}

void LibraryView::showPreview (const LibraryItem* item)
{
    if (item != nullptr) bar.show (*item);
    if (bar.isVisible() == (item != nullptr)) return;
    bar.setVisible (item != nullptr);
    resized();
    if (item != nullptr) list.box().scrollToEnsureRowIsOnscreen (list.chosenRow());
}

//==============================================================================
/** Sounds go to the current track if it has none yet, else to one of their own; single drums join the drums that are
    there, and effects go to the current track. Nothing is ever replaced this way. */
void LibraryView::place (const LibraryItem& chosen, bool shouldStay)
{
    auto item = chosen;
    if (item.kind == LibraryItem::Kind::audio && bar.item() && bar.item()->file == item.file) item.part = bar.item()->part;
    item.isSynced = previews.isSynced();
    previews.stop();

    using Where = placing::Place::Where;
    const auto role = item.role();
    placing::Place to { Where::below, workspace.selection.track() };
    if (to.track < 0 && role != LibraryItem::Role::effect) to.track = 0;
    if (role == LibraryItem::Role::effect) to.where = Where::header;
    if (role == LibraryItem::Role::loop && placing::kindOf (workspace, to.track) == commands::TrackKind::audio)
    {
        // On the chosen track after what is there, but never over it.
        const auto onTrack = placing::plan (workspace, { item }, { Where::header, to.track });
        const bool isTaken = std::ranges::any_of (workspace.scene.clipList(), [&] (auto& c) { return c.owner == to.track && c.start < onTrack.start + onTrack.length && c.end() > onTrack.start; });
        if (! isTaken) to.where = Where::header;
    }

    const auto* current = workspace.scene.track (to.track);
    const bool isWaiting = current != nullptr && ! current->isGroup && placing::kindOf (workspace, to.track) == commands::TrackKind::empty;
    if (isWaiting && role != LibraryItem::Role::loop && role != LibraryItem::Role::notes) to = { Where::header, to.track };
    else if (role == LibraryItem::Role::drum) if (const int drums = placing::drumsFor (workspace)) to = { Where::steps, 0, -1, 0, 0, drums };

    if (role == LibraryItem::Role::effect && to.track == 0) return workspace.report ({ "choose a track for the effect first" });
    if (role == LibraryItem::Role::effect && to.track < 0) to.where = Where::chain, to.after = placing::lastDeviceOn (workspace, to.track);
    const auto plan = placing::plan (workspace, { item }, to);
    if (! plan.isPossible()) return workspace.report ({ plan.words.toStdString() });
    if (adding::run (workspace, plan.label, plan.script, shouldStay ? adding::Then::stay : adding::Then::go)) host.kept.noteUse (item.id());
}

void LibraryView::act (const SoundRow& row)
{
    if (row.type == SoundRow::Type::missing)            { if (host.locateMissing) host.locateMissing(); }
    else if (row.id == SoundRows::findPlugins)          workspace.perform<commands::PluginScan> ({});
    else if (row.id == SoundRows::pluginFolders)        showPluginSearchMenu (workspace);
    else if (row.id == SoundRows::addFolder && host.chooseFolder)
        host.chooseFolder ([view = SafePointer (this)] (const juce::File& folder) { if (view != nullptr) view->addFolder (folder); });
}

void LibraryView::addToMenu (const SoundRow& row, juce::PopupMenu& menu)
{
    auto folders = host.sounds.folders();
    const auto folder = std::ranges::find (folders, row.folder, &library::SoundLibrary::Folder::file);
    if (row.folder == juce::File() || folder == folders.end()) return;

    const auto at = folder - folders.begin();
    menu.addItem ("Show in folder", [file = row.folder] { file.revealToUser(); });
    if (folder->pack.isNotEmpty()) return;
    menu.addItem ("Read again", [this] { host.sounds.readAgain(); });
    menu.addItem ("Let agents use these sounds", true, folder->mayAgentsUse, [this, folders, at] () mutable { folders[(std::size_t) at].mayAgentsUse ^= true; host.sounds.setFolders (std::move (folders)); });
    menu.addItem ("Remove from library", [this, folders, at] () mutable { folders.erase (folders.begin() + at); host.sounds.setFolders (std::move (folders)); });
}
}
