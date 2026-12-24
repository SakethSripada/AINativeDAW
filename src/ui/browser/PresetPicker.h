#pragma once

#include "ui/browser/PresetShelf.h"
#include "ui/controls/Button.h"
#include "ui/controls/SearchField.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Puts a preset in the place of a device: into it if it is of that kind, or as the track's new instrument. */
bool usePreset (Workspace&, int device, const PresetShelf::Entry&);

/** The presets that could take a device's place, or without a device those that play notes: categories on the left, and what is in the chosen one on the right.
    Choosing one plays it without changing the project; Return or a double click uses it. */
class PresetPicker final : public juce::Component
{
public:
    PresetPicker (Workspace&, int device);
    ~PresetPicker() override;

    std::function<void()> onClose;
    std::function<void()> onSave;           // save what the device is set to now
    std::function<bool (const PresetShelf::Entry&)> onUse;      // in place of putting it where the device is; false keeps this open

    /** An action below the list in place of saving, which needs a device. */
    void setOther (const juce::String& text, std::function<void()>);

    void searchFor (const juce::String&);
    void chooseCategory (const std::string& id);

    /** What the right side lists, as places in the shelf; -1 stands for a heading. */
    std::vector<int> shown() const;
    std::vector<std::pair<juce::String, int>> categories() const;       // with their counts
    int selected() const;                   // in the shelf, or -1
    const PresetShelf& presets() const      { return shelf; }

    /** The arrow keys: through the presets, and with an empty search field through the categories. */
    bool keyPressed (const juce::KeyPress&) override;
    void useSelected();

    void resized() override;
    void paint (juce::Graphics&) override;
    void visibilityChanged() override       { search.grabKeyboardFocus(); }
    void parentHierarchyChanged() override  { search.grabKeyboardFocus(); }

private:
    struct Row { int entry = -1; juce::String heading; };

    /** Both lists only draw and report. */
    struct Rows final : public juce::ListBoxModel
    {
        std::function<int()> count;
        std::function<void (int, juce::Graphics&, juce::Rectangle<int>, bool)> draw;
        std::function<void (int)> choose, use;
        std::function<juce::String (int)> nameOf;

        int getNumRows() override                                                           { return count(); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool isSelected) override     { if (row < count()) draw (row, g, { w, h }, isSelected); }
        void listBoxItemClicked (int row, const juce::MouseEvent&) override                 { choose (row); }
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override           { use (row); }
        juce::String getNameForRow (int row) override                                       { return row < count() ? nameOf (row) : juce::String(); }
    };

    struct Keys final : public juce::KeyListener
    {
        explicit Keys (PresetPicker& p) : picker (p) {}
        bool keyPressed (const juce::KeyPress& key, juce::Component*) override      { return picker.keyPressed (key); }
        PresetPicker& picker;
    };

    Workspace& workspace;
    juce::WeakReference<Workspace> safeWorkspace { &workspace };
    const int device;
    const PresetShelf shelf;
    std::string deviceType;
    bool isInstrument = false, isSearching = false, isUnheard = false;       // unheard is what a search selected

    std::vector<PresetShelf::Category> groups;      // of those that can take the place, "All" first
    std::vector<Row> rows;
    std::vector<std::string> words;                 // that narrow the list, from the chips
    std::vector<std::unique_ptr<Button>> chips;

    Rows groupRows, presetRows;
    Keys keys { *this };
    SearchField search { "Search presets", "Search presets: dark bell, trap kick..." };
    juce::ListBox groupList { "Categories", &groupRows }, presetList { "Presets", &presetRows };
    Button use { "Use this preset", Icon::check, "Use", Button::Face::solid }, save { "Save as preset", Icon::none, "Save as preset..." };

    bool canTakePlace (const PresetShelf::Entry&) const;
    void makeGroups();
    void searchChanged();
    void update();
    void updateChips();
    void play (int row);
    void step (int by);
    void select (int entry);
    void drawGroup (int row, juce::Graphics&, juce::Rectangle<int>, bool isSelected);
    void drawPreset (int row, juce::Graphics&, juce::Rectangle<int>, bool isSelected);
};

/** Opens the picker beside a part of the screen, for something in a window. */
void showPresetPicker (Workspace&, int device, juce::Component& window, juce::Rectangle<int> screenArea);
}
