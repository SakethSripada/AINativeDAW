#include "PresetPicker.h"
#include "base/Text.h"
#include "commands/PresetCommands.h"
#include "library/PresetWords.h"
#include "ui/browser/Placing.h"
#include "ui/devices/DeviceActions.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr int rowHeight = 24, groupWidth = 150, chipHeight = 20, inset = 8;
constexpr const char* everything = "all";
}

bool usePreset (Workspace& w, int device, const PresetShelf::Entry& e)
{
    const auto* d = w.scene.device (device);
    if (d == nullptr) return false;
    if (e.missing.isNotEmpty()) { w.report (Error { e.missing.toStdString() }); return false; }

    BrowserItem item;
    item.kind = BrowserItem::Kind::preset;
    item.name = e.name;
    item.device = e.preset.device;
    item.isInstrument = e.isInstrument;
    auto script = placing::intoDevice (w, device, { item });
    if (! script && e.isInstrument)
        script = "sound.use(" + toJuce (quoteText (e.preset.device + "/" + e.preset.name)) + ", on=" + toJuce (trackRef (w.scene.channelOf (device)).toString())
                    + ", instead=" + toJuce (deviceRef (device).toString()) + ")";
    return script && w.run ("Load " + e.name, *script).has_value();
}

PresetPicker::PresetPicker (Workspace& w, int d) : workspace (w), device (d)
{
    setTitle ("Presets");
    if (const auto* item = workspace.scene.device (device)) deviceType = item->type;
    const auto* plugin = workspace.session.project().device (device);
    isInstrument = plugin == nullptr || const_cast<te::Plugin*> (plugin)->isSynth();
    save.setVisible (plugin != nullptr);

    search.onTextChange = [this] { searchChanged(); };
    search.onReturnKey = [this] { useSelected(); };
    search.onEscapeKey = [this] { if (onClose) onClose(); };
    search.addKeyListener (&keys);

    groupRows.count = [this] { return (int) groups.size(); };
    groupRows.draw = [this] (int row, juce::Graphics& g, juce::Rectangle<int> area, bool isSelected) { drawGroup (row, g, area, isSelected); };
    groupRows.nameOf = [this] (int row) { return groups[(std::size_t) row].name + ", " + juce::String (groups[(std::size_t) row].count); };
    groupRows.choose = [this] (int row) { if (row < (int) groups.size()) chooseCategory (groups[(std::size_t) row].id); };
    groupRows.use = [] (int) {};

    presetRows.count = [this] { return (int) rows.size(); };
    presetRows.draw = [this] (int row, juce::Graphics& g, juce::Rectangle<int> area, bool isSelected) { drawPreset (row, g, area, isSelected); };
    presetRows.nameOf = [this] (int row) { const auto& r = rows[(std::size_t) row]; return r.entry < 0 ? r.heading : shelf[r.entry].name; };
    presetRows.choose = [this] (int row) { play (row); };
    presetRows.use = [this] (int row) { presetList.selectRow (row); useSelected(); };

    for (auto* list : { &groupList, &presetList })
    {
        list->setRowHeight (rowHeight);
        list->setColour (juce::ListBox::backgroundColourId, color::menu);
        list->setWantsKeyboardFocus (false);
        list->getViewport()->setScrollBarThickness (10);
    }

    use.onClick = [this] { useSelected(); };
    save.onClick = [this] { if (onSave) onSave(); };
    for (auto* c : std::initializer_list<juce::Component*> { &search, &groupList, &presetList, &use }) addAndMakeVisible (c);
    addChildComponent (save);

    makeGroups();
    setSize (540, 440);

    // It opens at the preset that is loaded, or where one for this device would be.
    const int now = plugin != nullptr ? shelf.find (deviceType, plugin->state[ids::presetName].toString().toStdString()) : -1;
    const auto* track = workspace.scene.track (workspace.scene.channelOf (device));
    const int start = now >= 0 || ! isInstrument ? now : shelf.startFor (deviceType, track != nullptr ? track->name : juce::String(), [this] (auto& e) { return canTakePlace (e); });
    const auto home = start >= 0 ? presets::categoryOf (shelf[start].preset) : std::string();
    chooseCategory (std::ranges::any_of (groups, [&] (auto& g) { return g.id == home; }) ? home : groups.front().id);
    select (now);
}

void PresetPicker::setOther (const juce::String& text, std::function<void()> run)
{
    save.setLabel (text);
    save.setButtonText (text);
    save.onClick = std::move (run);
    save.setVisible (true);
    resized();
}

PresetPicker::~PresetPicker()       { if (workspace.onAudition) workspace.onAudition (nullptr); }

bool PresetPicker::canTakePlace (const PresetShelf::Entry& e) const     { return e.isInstrument == isInstrument && (isInstrument || e.preset.device == deviceType); }

/** The shelf without what can't go here. */
void PresetPicker::makeGroups()
{
    PresetShelf::Category all { everything, "All" };

    for (auto c : shelf.categories())
    {
        c.count = 0;
        for (auto& kind : c.kinds)
        {
            std::erase_if (kind.entries, [&] (int i) { return ! canTakePlace (shelf[i]); });
            c.count += (int) kind.entries.size();
        }

        std::erase_if (c.kinds, [] (auto& k) { return k.entries.empty(); });
        if (c.count == 0) continue;
        if (c.id != PresetShelf::own) { all.kinds.push_back ({ c.name, c.all() }); all.count += c.count; }
        groups.push_back (std::move (c));
    }

    // The user's that belong nowhere are in no other category.
    if (const auto* own = shelf.category (PresetShelf::own))
    {
        PresetShelf::Kind rest { "Without a category", {} };
        for (int i : own->all()) if (canTakePlace (shelf[i]) && shelf[i].preset.category.empty()) rest.entries.push_back (i);
        all.count += (int) rest.entries.size();
        if (! rest.entries.empty()) all.kinds.push_back (std::move (rest));
    }

    groups.insert (groups.begin(), std::move (all));
    groupList.updateContent();
}

void PresetPicker::chooseCategory (const std::string& id)
{
    for (std::size_t i = 0; i < groups.size(); ++i) if (groups[i].id == id) groupList.selectRow ((int) i);
    update();
}

void PresetPicker::searchFor (const juce::String& text)
{
    search.setText (text, false);
    searchChanged();
}

/** The first letter looks everywhere. A category that is chosen after that narrows what was found. */
void PresetPicker::searchChanged()
{
    if (std::exchange (isSearching, ! search.isEmpty()) != isSearching && isSearching) groupList.selectRow (0);
    update();
}

/** Without words the category as it is sorted, and with some what fits best first. */
void PresetPicker::update()
{
    const auto& group = groups[(std::size_t) juce::jmax (0, groupList.getSelectedRow())];
    auto query = search.getText().trim();
    for (auto& w : words) query << " " << toJuce (w);
    rows.clear();

    if (query.isEmpty())
    {
        for (auto& kind : group.kinds)
        {
            if (group.kinds.size() > 1) rows.push_back ({ -1, kind.name.isNotEmpty() ? kind.name : juce::String ("Other") });
            for (int i : kind.entries) rows.push_back ({ i });
        }
    }
    else
    {
        const auto inGroup = group.all();
        const auto add = [&] (const std::vector<int>& found) { for (int i : found) if (std::ranges::count (inGroup, i) > 0) rows.push_back ({ i }); };
        add (shelf.search (query));
        if (rows.empty()) add (shelf.closest (query));
        if (! rows.empty() && presets::fit (shelf[rows.front().entry].preset, query.toStdString()) == 0) rows.insert (rows.begin(), { -1, "None has all of these words. The closest:" });
    }

    isUnheard = false;

    presetList.setVisible (! rows.empty());
    presetList.updateContent();
    presetList.deselectAllRows();
    presetList.setVerticalPosition (0);
    if (! search.isEmpty()) for (std::size_t i = 0; i < rows.size(); ++i) if (rows[i].entry >= 0) { presetList.selectRow ((int) i); isUnheard = true; break; }
    updateChips();
    presetList.repaint();
    repaint();
}

/** The words that most of what is listed has. Those in use come first and stay, so that they can be taken back. */
void PresetPicker::updateChips()
{
    std::map<std::string, int> counts;
    for (auto& r : rows)
        if (r.entry >= 0)
            for (auto* list : { &shelf[r.entry].preset.characters, &shelf[r.entry].preset.genres })
                for (auto& w : *list) ++counts[w];

    const int most = shown().empty() ? 0 : (int) std::ranges::count_if (rows, [] (auto& r) { return r.entry >= 0; });
    std::vector<std::pair<std::string, int>> common;
    for (auto& c : counts) if (c.second < most && std::ranges::count (words, c.first) == 0) common.push_back (c);
    std::ranges::stable_sort (common, std::greater(), &std::pair<std::string, int>::second);

    chips.clear();
    int x = inset;
    const auto add = [&] (const std::string& word, bool isOn)
    {
        auto chip = std::make_unique<Button> (toJuce (presets::shownWord (word)), Icon::none, toJuce (presets::shownWord (word)), Button::Face::solid);
        const int width = chip->idealWidth() - 4;
        if (x + width > getWidth() - inset) return;
        chip->setToggleState (isOn, juce::dontSendNotification);
        chip->setTooltip (isOn ? "Show all again" : "Show only these");
        chip->setWantsKeyboardFocus (false);
        chip->setBounds (x, inset + size::controlHeight + 6, width, chipHeight);
        x += width + size::gap;

        // Later, because this deletes the chip.
        chip->onClick = [safe = SafePointer (this), word, isOn]
        {
            juce::MessageManager::callAsync ([safe, word, isOn]
            {
                if (safe == nullptr) return;
                if (isOn) std::erase (safe->words, word); else safe->words.push_back (word);
                safe->update();
            });
        };
        addAndMakeVisible (*chip);
        chips.push_back (std::move (chip));
    };

    for (auto& w : words) add (w, true);
    for (auto& c : common) add (c.first, false);
}

std::vector<int> PresetPicker::shown() const
{
    std::vector<int> result;
    for (auto& r : rows) result.push_back (r.entry);
    return result;
}

std::vector<std::pair<juce::String, int>> PresetPicker::categories() const
{
    std::vector<std::pair<juce::String, int>> result;
    for (auto& g : groups) result.emplace_back (g.name, g.count);
    return result;
}

int PresetPicker::selected() const
{
    const int row = presetList.getSelectedRow();
    return row >= 0 && row < (int) rows.size() ? rows[(std::size_t) row].entry : -1;
}

void PresetPicker::select (int entry)
{
    for (std::size_t i = 0; i < rows.size(); ++i) if (entry >= 0 && rows[i].entry == entry) presetList.selectRow ((int) i);
}

//==============================================================================
void PresetPicker::play (int row)
{
    if (row < 0 || row >= (int) rows.size() || rows[(std::size_t) row].entry < 0) return;
    const auto& e = shelf[rows[(std::size_t) row].entry];
    presetList.selectRow (row);
    isUnheard = false;
    repaint();
    if (workspace.onAudition) workspace.onAudition (e.missing.isEmpty() ? &e.preset : nullptr);
}

void PresetPicker::step (int by)
{
    // What a search selected hasn't been heard, so the first key down plays that.
    if (isUnheard && by > 0) return play (presetList.getSelectedRow());

    int row = presetList.getSelectedRow() + by;
    while (row >= 0 && row < (int) rows.size() && rows[(std::size_t) row].entry < 0) row += by;
    if (row >= 0) play (row);
}

bool PresetPicker::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
    {
        step (key == juce::KeyPress::upKey ? -1 : 1);
        return true;
    }

    if (! search.isEmpty() || (key != juce::KeyPress::leftKey && key != juce::KeyPress::rightKey)) return false;
    const int group = juce::jlimit (0, (int) groups.size() - 1, groupList.getSelectedRow() + (key == juce::KeyPress::leftKey ? -1 : 1));
    chooseCategory (groups[(std::size_t) group].id);
    return true;
}

void PresetPicker::useSelected()
{
    const int entry = selected();
    if (entry < 0 || ! (onUse ? onUse (shelf[entry]) : usePreset (workspace, device, shelf[entry]))) return;
    if (onClose) onClose();
}

//==============================================================================
void PresetPicker::resized()
{
    auto area = getLocalBounds().reduced (inset);
    search.setBounds (area.removeFromTop (size::controlHeight));
    area.removeFromTop (6 + chipHeight + 6);
    auto bottom = area.removeFromBottom (size::controlHeight);
    use.setBounds (bottom.removeFromRight (use.idealWidth()));
    save.setBounds (bottom.removeFromLeft (save.idealWidth()));
    area.removeFromBottom (6);
    groupList.setBounds (area.removeFromLeft (groupWidth));
    area.removeFromLeft (6);
    presetList.setBounds (area);
}

void PresetPicker::paint (juce::Graphics& g)
{
    g.setColour (color::text3);
    if (rows.empty()) drawText (g, "No preset has all of these words", TextStyle::body, presetList.getBounds().withHeight (60), juce::Justification::centred);

    const int entry = selected();
    if (entry < 0) return;
    const auto& e = shelf[entry];
    const auto place = juce::Rectangle<int> (save.getRight() + 6, use.getY(), use.getX() - save.getRight() - 12, use.getHeight());
    g.setColour (e.missing.isNotEmpty() ? color::mute : color::text2);
    drawText (g, e.missing.isNotEmpty() ? e.missing : e.preset.following.empty() ? e.name : e.name + ", with " + juce::String (e.preset.following.size()) + (e.preset.following.size() == 1 ? " more device" : " more devices"),
              TextStyle::small, place, juce::Justification::centredRight);
}

void PresetPicker::drawGroup (int row, juce::Graphics& g, juce::Rectangle<int> area, bool isSelected)
{
    const auto& group = groups[(std::size_t) row];
    if (isSelected) drawRaised (g, area.toFloat(), shade::row, size::radiusItem);
    auto text = area.reduced (8, 0);
    g.setColour (isSelected ? color::text2 : color::text3);
    drawText (g, juce::String (group.count), TextStyle::small, text.removeFromRight (28), juce::Justification::centredRight);
    g.setColour (isSelected ? color::text : color::text2);
    drawText (g, group.name, TextStyle::body, text);
}

void PresetPicker::drawPreset (int row, juce::Graphics& g, juce::Rectangle<int> area, bool isSelected)
{
    const auto& r = rows[(std::size_t) row];
    auto text = area.reduced (8, 0);

    if (r.entry < 0)
    {
        g.setColour (color::text3);
        return drawText (g, r.heading, TextStyle::small, text.withTrimmedTop (4));
    }

    const auto& e = shelf[r.entry];
    const bool isMissing = e.missing.isNotEmpty();
    if (isSelected) drawRaised (g, area.toFloat(), shade::onFace, size::radiusItem);
    const auto detail = isMissing ? juce::String ("needs a sound pack") : e.detail;
    g.setColour (isSelected ? color::ink : color::text3);
    drawText (g, detail, TextStyle::small, text.removeFromRight (juce::jmin (text.getWidth() / 2 - 8, juce::roundToInt (textWidth (detail, TextStyle::small)) + 2)), juce::Justification::centredRight);
    g.setColour (isSelected ? color::ink : isMissing ? color::textOff : color::text);
    drawText (g, e.name, TextStyle::body, text.withTrimmedRight (6));
}

void showPresetPicker (Workspace& w, int device, juce::Component& below, std::optional<juce::Rectangle<int>> part)
{
    if (w.scene.device (device) == nullptr) return;
    auto picker = std::make_unique<PresetPicker> (w, device);
    const auto close = [p = juce::Component::SafePointer (picker.get())] { if (p != nullptr) if (auto* box = p->findParentComponentOfClass<juce::CallOutBox>()) box->dismiss(); };
    picker->onClose = close;
    picker->onSave = [&w, device, close, safe = juce::Component::SafePointer (&below)]
    {
        close();
        if (safe != nullptr) askToSavePreset (w, device, *safe);
    };

    auto* window = below.getTopLevelComponent();
    juce::CallOutBox::launchAsynchronously (std::move (picker), window->getLocalArea (&below, part.value_or (below.getLocalBounds())), window);
}
}
