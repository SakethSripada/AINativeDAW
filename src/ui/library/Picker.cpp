#include "Picker.h"
#include "commands/PluginLibraryCommands.h"
#include "ui/devices/plugins/PluginSearchMenu.h"
#include "library/PresetWords.h"
#include "library/SoundKinds.h"
#include "ui/devices/DeviceActions.h"
#include "ui/library/Adding.h"
#include "ui/library/DropGuide.h"
#include "ui/library/Scripts.h"
#include "ui/support/WindowServices.h"
#include "ui/theme/Kinds.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
using Page = SoundRows::Page;
}

Picker::Picker (Workspace& w, LibraryHost h, const PickerRequest& request)
    : workspace (w), host (std::move (h)), goal (w, request), previews (w, host.player, host.phrases, host.state.preview), rows (host.kept, openBranches),
      list (previews, host.kept, rows), inputList (w), bar (w, previews)
{
    setTitle (goal.title());
    setWantsKeyboardFocus (true);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);

    search.setIndents (26, 0);
    search.onTextChange = [this] { searchFor (search.getText()); };
    search.onReturnKey = [this]
    {
        list.takeKeyboard();
        if (list.chosen() == nullptr) return (void) list.chooseFirst();
        if (list.canHear()) list.hear(); else addChosen (false);            // there is nothing to wait for
    };
    search.onEscapeKey = [this] { if (search.isEmpty()) return close(); search.clear(); list.takeKeyboard(); };
    search.addKeyListener (&searchKeys);

    places.onChoose = [this] (const std::string& id) { search.setText ({}, false); rows.query.files = {}; before.clear(); go (id); };
    places.onLeave = [this] { if (showsInputs()) return addChosen (false); list.takeKeyboard(); if (list.chosen() == nullptr) list.chooseFirst(); };

    list.onList = [this] { rows.listPlace(); };
    list.onChoose = [this] (const LibraryItem* item) { show (item); };
    list.onAdd = [this] (const LibraryItem& item, bool shouldStay) { addSound (item, shouldStay); };
    list.onAction = [this] (const SoundRow& row) { act (row); };
    list.onType = [this] (juce::juce_wchar c) { search.grabKeyboardFocus(); search.moveCaretToEnd(); search.insertTextAtCaret (juce::String::charToString (c)); };
    list.onDrag = [this] (LibraryItem& item)
    {
        item.isSynced = previews.isSynced();
        if (bar.item() && bar.item()->id() == item.id()) item.part = bar.item()->part;
        return true;
    };
    bar.onDrag = [this] (LibraryItem item)
    {
        item.isSynced = previews.isSynced();
        servicesOf (*this).startDrag (new DraggedItems ({ std::move (item) }), bar, emptyDragImage());
    };
    list.setAddWord (goal.isChange() ? "Use" : "Add");

    fillWords (feel, "Any feel", presets::characters(), &SoundRows::Query::feel);
    fillWords (style, "Any style", presets::genres(), &SoundRows::Query::style);
    target.onChange = [this] (int id) { wantedTarget = (PickerGoal::Target) (id - 1); refreshTarget(); };

    phrase.setToggleState (host.state.addsPhrase, juce::dontSendNotification);
    phrase.onClick = [this] { host.state.addsPhrase = phrase.getToggleState(); };
    phrase.setTooltip ("The notes that you hear come along as the first clip, in the song's key and tempo");
    add.onClick = [this] { addChosen (juce::ModifierKeys::currentModifiers.isShiftDown()); };
    add.setToggleState (true, juce::dontSendNotification);
    cross.onClick = [this] { close(); };
    save.onClick = [this] { askToSavePreset (workspace, goal.deviceToSave(), *this); };
    inputList.onAdd = [this] (const recording::AudioInput& input) { addInput (input); };
    inputList.onChoose = [this] { refreshTarget(); };

    for (auto* c : std::initializer_list<juce::Component*> { &search, &places, &feel, &style, &list, &add, &cross }) addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &target, &inputList, &bar, &phrase, &save }) addChildComponent (c);
    save.setVisible (goal.deviceToSave() != 0);

    rows.setSounds (host.sounds.index(), host.sounds.folders());
    host.sounds.addListener (this);
    workspace.addListener (this);
    rows.query = goal.start (host.state.lastPlace);
    listPlaces();
    const auto current = goal.current();
    go (goal.what() == PickerGoal::What::input ? record : goal.isForEffects() ? std::string (allEffects) : rows.query.place);
    if (! current.empty()) (void) list.choose (current, false);
    else if (list.chosen() == nullptr) (void) list.chooseFirst (false);
}

Picker::~Picker()
{
    workspace.removeListener (this);
    host.sounds.removeListener (this);
}

//==============================================================================
void Picker::listPlaces()
{
    std::vector<PlaceList::Entry> all;
    const auto from = [&] (const std::string& id, const juce::String& name, int count, bool startsGroup = false)
    {
        const auto& look = kindLook (id);
        all.push_back ({ id, name.isNotEmpty() ? name : toJuce (look.name), look.icon, look.color, count, startsGroup });
    };

    const auto page = goal.isForEffects() ? Page::effects : Page::sounds;
    bool startsGroup = false;
    for (auto& p : rows.places (page))
    {
        const bool isPlugins = p.id == "plugins", isKept = p.id == "favorites" || p.id == "recent";
        from (p.id, p.name, p.count, ! isKept && (isPlugins || startsGroup));
        startsGroup = isKept;
    }

    if (goal.isForEffects())
    {
        int total = 0;
        const auto sorts = rows.seconds (Page::effects, {});
        for (auto& s : sorts) total += s.count;
        all.push_back ({ allEffects, "All effects", Icon::settings, color::text2, total, startsGroup });
        for (auto& s : sorts) all.push_back ({ "sort/" + s.id, s.name, Icon::none, color::text2, s.count });
        from ("plugins", {}, (int) std::ranges::count (library::Catalog::get().search ({}, library::effectKind), library::SoundEntry::Type::plugin, &library::SoundEntry::type), true);
    }
    else
    {
        all.push_back ({ files, "Audio file or loop", kindLook ("audio").icon, color::text2, (int) host.sounds.index()->sounds.size() });
        if (goal.what() == PickerGoal::What::sound || goal.what() == PickerGoal::What::input)
        {
            all.push_back ({ record, "Record a voice or instrument", kindLook ("record").icon, color::record, -1 });
            all.push_back ({ emptyTrack, "Empty track", kindLook ("empty").icon, color::text2, -1 });
        }
    }

    // The presets of one device need no kinds.
    if (! rows.query.device.empty()) std::erase_if (all, [] (auto& e) { return e.id != allEffects; });
    places.setEntries (std::move (all));
}

void Picker::go (const std::string& place)
{
    places.setChosen (place);
    if (showsInputs()) inputList.open(); else inputList.close();
    inputList.setVisible (showsInputs());
    list.setVisible (! showsInputs());

    auto& q = rows.query;
    const bool isSort = place.starts_with ("sort/");
    q.second = isSort ? place.substr (5) : std::string();
    q.feel.clear();
    q.style.clear();
    feel.setSelected (0);
    style.setSelected (0);
    q.page = goal.isForEffects() ? Page::effects : place == files ? Page::samples : Page::sounds;
    q.place = isSort || place == allEffects || place == files || place == record || place == emptyTrack ? std::string() : place;
    if (goal.what() == PickerGoal::What::sound && q.page == Page::sounds && ! q.place.empty()) host.state.lastPlace = q.place;
    if (place == emptyTrack) q.place = "\n";            // nothing is listed under it

    listSeconds();
    relist();
    show (nullptr);
    (void) list.chooseFirst (false);
}

void Picker::searchFor (const juce::String& words)
{
    search.setText (words, false);
    rows.query.files.words = words;

    // Files have a search of their own, and only a drum can become a drum.
    if (words.trim().isEmpty() && ! before.empty()) return go (std::exchange (before, {}));
    if (words.trim().isNotEmpty() && before.empty() && places.chosen() != files && goal.what() != PickerGoal::What::drum)
    {
        before = places.chosen();
        return go ({});
    }

    relist();
    (void) list.chooseFirst (false);
}

void Picker::relist()
{
    list.start();
    show (nullptr);
    resized();
    repaint();
}

/** What a kind divides into, as buttons over the list. */
void Picker::listSeconds()
{
    seconds.clear();
    const auto& q = rows.query;
    if (q.page != Page::sounds || q.place.empty() || std::ranges::none_of (library::soundKinds(), [&] (auto& k) { return k.id == q.place; })) return;
    const auto all = rows.seconds (Page::sounds, q.place);
    if (all.size() < 2) return;

    for (auto& s : all)
    {
        if (s.id.empty()) continue;
        auto& chip = *seconds.emplace_back (std::make_unique<Button> (s.name, Icon::none, s.name, Button::Face::solid));
        chip.setToggleState (q.second == s.id, juce::dontSendNotification);
        chip.setWantsKeyboardFocus (false);
        chip.onClick = [this, id = s.id, &chip]
        {
            rows.query.second = rows.query.second == id ? std::string() : id;
            for (auto& other : seconds) other->setToggleState (other.get() == &chip && ! rows.query.second.empty(), juce::dontSendNotification);
            relist();
            (void) list.chooseFirst();
            list.takeKeyboard();
        };
        addAndMakeVisible (chip);
    }
}

void Picker::fillWords (Dropdown& menu, const juce::String& any, std::span<const std::string_view> words, std::string SoundRows::Query::* member)
{
    std::vector<Dropdown::Item> items { { 0, any } };
    for (std::size_t i = 0; i < words.size(); ++i)
    {
        auto word = toJuce (presets::shownWord (words[i]));
        items.push_back ({ (int) i + 1, word.substring (0, 1).toUpperCase() + word.substring (1) });
    }
    menu.setItems (std::move (items));
    menu.onChange = [this, words, member] (int id)
    {
        rows.query.*member = id > 0 ? std::string (words[(std::size_t) id - 1]) : std::string();
        relist();
        (void) list.chooseFirst (false);
    };
}

//==============================================================================
void Picker::show (const LibraryItem* item)
{
    if (item != nullptr) bar.show (*item);
    bar.setVisible (item != nullptr && ! showsInputs());
    added.clear();
    refreshTarget();
}

PickerGoal::Target Picker::chosenTarget() const
{
    for (auto& c : choices) if (c.target == wantedTarget) return c.target;
    return choices.empty() ? PickerGoal::Target::newTrack : choices.front().target;
}

void Picker::refreshTarget()
{
    const auto* item = showsInputs() ? nullptr : list.chosen();
    choices = item != nullptr ? goal.targetsFor (*item) : std::vector<PickerGoal::Choice>();
    std::vector<Dropdown::Item> items;
    for (auto& c : choices) items.push_back ({ (int) c.target + 1, c.name });
    target.setItems (std::move (items));
    target.setSelected ((int) chosenTarget() + 1);
    target.setVisible (choices.size() > 1);

    const bool isInput = showsInputs() && inputList.chosen() != nullptr, isEmptyTrack = places.chosen() == emptyTrack;
    add.setLabel (isInput || isEmptyTrack ? juce::String ("Add") : goal.verbFor (chosenTarget()));
    add.setEnabled (item != nullptr || isInput || isEmptyTrack);
    phrase.setVisible (item != nullptr && goal.canHavePhrase (*item, chosenTarget()));
    resized();
    repaint();
}

void Picker::addChosen (bool shouldStay)
{
    if (places.chosen() == emptyTrack)  return addEmptyTrack();
    if (showsInputs())                  { if (const auto* input = inputList.chosen()) addInput (recording::AudioInput (*input)); return; }
    list.addChosen (shouldStay);
}

void Picker::addSound (const LibraryItem& chosen, bool shouldStay)
{
    auto item = chosen;
    if (item.kind == LibraryItem::Kind::audio && bar.item() && bar.item()->file == item.file) item.part = bar.item()->part;
    item.isSynced = previews.isSynced();
    previews.stop();

    const auto fit = previews.fit();
    const auto plan = goal.planFor (item, chosenTarget(), phrase.isVisible() && phrase.getToggleState() ? &fit : nullptr);
    if (! plan.isPossible()) return workspace.report ({ plan.words.toStdString() });

    // Once the list is gone the keyboard goes to what was added, so that comes last.
    auto& w = workspace;
    host.kept.noteUse (item.id());
    if (! shouldStay) setVisible (false);
    if (! adding::run (w, plan.label, plan.script, shouldStay)) { setVisible (true); return; }
    if (! shouldStay) return close();
    added = plan.label.replace ("Add ", "Added ").replace ("Change ", "Changed ");
    listPlaces();
    repaint();
}

void Picker::addInput (const recording::AudioInput& input)
{
    // The track that asked for an input gets it.
    int track = goal.what() == PickerGoal::What::input ? workspace.selection.track() : 0;
    if (const auto kind = placing::kindOf (workspace, track); track <= 0 || (kind != commands::TrackKind::audio && kind != commands::TrackKind::empty) || workspace.scene.track (track)->isGroup)
    {
        const int above = workspace.selection.track();
        const auto done = workspace.run ("Add Voice", "track1 = track.add('Voice'" + (above > 0 ? ", after=" + scripts::nameOf (above) : juce::String()) + ")");
        if (! done) return;
        track = done->bindings.at ("track1").number;
    }

    inputList.close();
    workspace.recording.setSource (track, input.id);
    workspace.open ({ .view = View::notes, .track = track });
    close();
}

void Picker::addEmptyTrack()
{
    const int above = workspace.selection.track();
    const auto name = "Track " + juce::String (workspace.scene.trackList().size() + 1);
    const auto done = adding::run (workspace, "Add track", "track1 = track.add(" + scripts::quoted (name) + (above > 0 ? ", after=" + scripts::nameOf (above) : juce::String()) + ")");
    if (done) close();
}

void Picker::act (const SoundRow& row)
{
    if (row.id == SoundRows::findPlugins) workspace.perform<commands::PluginScan> ({});
    if (row.id == SoundRows::pluginFolders) showPluginSearchMenu (workspace);
    if (row.id == SoundRows::addFolder && host.chooseFolder)
        host.chooseFolder ([safe = SafePointer (this), folderOf = host] (const juce::File& folder) { if (safe != nullptr) (void) folderOf.addFolder (folder); });
}

void Picker::soundsChanged()
{
    rows.setSounds (host.sounds.index(), host.sounds.folders());
    listPlaces();
    list.update();
}

void Picker::pluginsChanged()
{
    if (pluginStatus (workspace).isEmpty()) { listPlaces(); list.update(); }
    repaint();
}

void Picker::setAside (bool should)
{
    isAside = should;
    setAlpha (should ? 0.0f : 1.0f);
}

void Picker::close()
{
    previews.stop();
    if (auto closed = std::exchange (onClose, {})) closed();        // which deletes this
}
}
