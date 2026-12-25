#pragma once

#include "ui/library/Previews.h"
#include "ui/library/SoundRows.h"
#include "ui/support/Hint.h"

namespace daw::ui
{
/** Shows rows of sounds. Whatever is chosen, by a click or with the arrow keys, is heard, and those beside it are
    made ready. Rows can be dragged into the song, marked as favorites and added. */
class SoundList final : public juce::Component, public HintSource, private juce::ListBoxModel, private library::KeptSounds::Listener
{
public:
    static constexpr int rowHeight = 24;

    SoundList (Previews&, library::KeptSounds&, SoundRows&);
    ~SoundList() override;

    /** Lists the rows again. Has to be set. */
    std::function<void()> onList;

    std::function<void (const LibraryItem*)> onChoose;                  // null if what is chosen can't be placed
    std::function<void (const LibraryItem&, bool shouldStay)> onAdd;    // Shift keeps a list open that closes after adding
    std::function<void (const SoundRow&)> onAction;                     // for actions and missing files
    std::function<void (const SoundRow&, juce::PopupMenu&)> onMenu;     // may add to the menu of a row
    std::function<void (juce::juce_wchar)> onType;                      // a letter was typed, which is for a search
    std::function<bool (LibraryItem&)> onDrag;                          // may change what is dragged

    void setAddWord (juce::String w)        { addWord = std::move (w); repaint(); }

    /** Lists again from the top, with nothing chosen. */
    void start();
    /** Lists again and keeps the place, and the choice on the same thing although its row moves. */
    void update();

    const LibraryItem* chosen() const       { return rows.itemAt (list.getSelectedRow()); }
    int chosenRow() const                   { return list.getSelectedRow(); }

    /** Chooses the first thing that can be heard, or the one with this id. */
    bool chooseFirst (bool shouldHear = true);
    bool choose (const std::string& id, bool shouldHear);

    /** Goes up or down past what divides the list. After a search the first step plays the first result. */
    void step (int by);
    bool canHear() const;
    void hear();
    void addChosen (bool shouldStay);
    void takeKeyboard()                     { list.grabKeyboardFocus(); }
    bool hasKeyboard() const                { return list.hasKeyboardFocus (true); }
    juce::ListBox& box()                    { return list; }

    void resized() override                 { list.setBounds (getLocalBounds()); }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { setHovered (-1); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    struct List final : public juce::ListBox
    {
        explicit List (SoundList& l) : ListBox ("Sounds", &l), owner (l) {}
        bool keyPressed (const juce::KeyPress& key) override                { return owner.press (key) || ListBox::keyPressed (key); }
        juce::ScaledImage createSnapshotOfRows (const juce::SparseSet<int>&, int&, int&) override;
        SoundList& owner;
    };

    Previews& previews;
    library::KeptSounds& kept;
    SoundRows& rows;
    List list { *this };
    juce::String addWord { "Add" };
    int hovered = -1, lastSelected = -1;
    bool wasJustSelected = false, isSilent = false;
    bool isUnheard = false;             // the first one was only marked, so the key down starts with it

    bool press (const juce::KeyPress&);
    void open (int row);
    void setHovered (int row);
    void toggleFavorite (const LibraryItem&);
    int addWidth() const;

    /** The parts of a row that are buttons, within the row. */
    juce::Rectangle<int> starArea (int width) const;
    juce::Rectangle<int> addArea (int width) const;

    int getNumRows() override               { return (int) rows.rows().size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool isSelected) override;
    juce::Component* refreshComponentForRow (int row, bool isSelected, juce::Component* existing) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int lastRow) override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>&) override;
    juce::String getNameForRow (int row) override;
    juce::String getTooltipForRow (int row) override;
    void keptSoundsChanged() override;
    std::optional<SoundRow> rowAt (int) const;
    int nearest (const SoundRow&, int before) const;        // where such a row is now, or -1
};
}
