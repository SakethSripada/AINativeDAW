#pragma once

#include "ui/controls/CheckBox.h"
#include "ui/controls/Choice.h"
#include "ui/controls/SearchField.h"
#include "ui/library/InputList.h"
#include "ui/library/LibraryHost.h"
#include "ui/library/PickerGoal.h"
#include "ui/library/PlaceList.h"
#include "ui/library/PreviewBar.h"
#include "ui/library/SoundList.h"

namespace daw::ui
{
/** The list of all sounds, open to add one or to change one. It lies over the whole window without darkening it,
    beside what was clicked, and goes when something was added, with Escape or with a click beside it. The song can
    play on, and the whole thing works without a mouse. */
class Picker final : public juce::Component, private library::SoundLibrary::Listener, private juce::ChangeListener
{
public:
    static constexpr int widest = 860, highest = 600;

    Picker (Workspace&, LibraryHost, const PickerRequest&);
    ~Picker() override;

    std::function<void()> onClose;

    /** Within the parent: what it was opened from, and what it should leave in view if it can. */
    void placeBeside (juce::Rectangle<int> from, juce::Rectangle<int> keepClear);

    SoundList& sounds()                 { return list; }
    PlaceList& kinds()                  { return places; }
    InputList& inputs()                 { return inputList; }
    juce::TextEditor& searchField()     { return search; }

    /** Among everything that can be chosen, whichever kind is shown. Without words that kind is back. */
    void searchFor (const juce::String& words);
    Dropdown& goesTo()                  { return target; }
    Button& addButton()                 { return add; }
    CheckBox& withPhrase()              { return phrase; }
    juce::Rectangle<int> panel() const  { return box; }

    /** Adds what is chosen. */
    void addChosen (bool shouldStay);
    void close();
    void takeKeyboard();

    /** Before the search field gets a key. True if it was for the list. */
    bool pressInSearch (const juce::KeyPress&);

    /** Out of sight and out of the way of the mouse, while something from here is dragged into the song. */
    void setAside (bool);
    bool hitTest (int, int) override    { return ! isAside; }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    static constexpr const char* allEffects = "all", *files = "files", *record = "record", *emptyTrack = "empty";

    Workspace& workspace;
    LibraryHost host;
    const PickerGoal goal;
    Previews previews;
    std::set<juce::String> openBranches;            // of the user's files
    SoundRows rows;
    SearchField search { "Search all sounds", "Type to search" };
    PlaceList places;
    std::vector<std::unique_ptr<Button>> seconds;
    Dropdown feel { "Feel" }, style { "Style" }, target { "Goes to" };
    SoundList list;
    InputList inputList;
    PreviewBar bar;
    CheckBox phrase { "With this example as a clip" };
    Button add { "Add", Icon::none, "Add", Button::Face::solid }, cross { "Close", Icon::cross }, save { "Save as preset", Icon::none, "Save as preset...", Button::Face::ghost };
    juce::Rectangle<int> box, from, clear;
    std::vector<PickerGoal::Choice> choices;
    bool isAside = false;
    std::optional<PickerGoal::Target> wantedTarget;                 // chosen by hand
    std::string before;                                             // the kind that a search left
    juce::String added;                                             // the last one, while the list stays open

    struct SearchKeys final : public juce::KeyListener
    {
        explicit SearchKeys (Picker& p) : picker (p) {}
        bool keyPressed (const juce::KeyPress& key, juce::Component*) override      { return picker.pressInSearch (key); }
        Picker& picker;
    } searchKeys { *this };

    bool showsInputs() const                        { return places.chosen() == record; }
    void listPlaces();
    void go (const std::string& place);
    void relist();
    void listSeconds();
    void fillWords (Dropdown&, const juce::String& any, std::span<const std::string_view>, std::string SoundRows::Query::*);
    void show (const LibraryItem*);
    void refreshTarget();
    PickerGoal::Target chosenTarget() const;
    void addSound (const LibraryItem&, bool shouldStay);
    void addInput (const recording::AudioInput&);
    void addEmptyTrack();
    void act (const SoundRow&);

    void soundsChanged() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
};
}
