#pragma once

#include "ui/controls/Choice.h"
#include "ui/controls/SearchField.h"
#include "ui/library/LibraryHost.h"
#include "ui/library/PreviewBar.h"
#include "ui/library/SoundList.h"
#include "ui/support/Pane.h"

namespace daw::ui
{
/** The library that stays open beside the song: all sounds, the user's own files, effects and what the song uses.
    Everything in it is heard with one click, and dragged to where it should go or added with another. */
class LibraryView final : public Pane, private library::SoundLibrary::Listener, private commands::Session::Listener, private juce::ChangeListener
{
public:
    static constexpr int usualWidth = libraryWidth, narrowest = 220, widest = 460;
    using State = LibraryState;
    using Host = LibraryHost;

    LibraryView (Workspace&, Host);
    ~LibraryView() override;

    SoundList& sounds()                     { return list; }
    SoundRows& contents()                   { return rows; }
    PreviewBar& preview()                   { return bar; }

    void show (SoundRows::Page);
    void searchFor (const juce::String& text);
    void addFolder (const juce::File&);

    /** Puts the keyboard in the search field. */
    void startSearch()                      { search.grabKeyboardFocus(); search.selectAll(); }

    bool stepBack() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void focusGained (FocusChangeType) override         { list.takeKeyboard(); }

private:
    Workspace& workspace;
    Host host;
    Previews previews;
    SoundRows rows;
    Segmented pages;
    SearchField search { "Search the library", "Search sounds, samples, effects" };

    struct SearchKeys final : public juce::KeyListener
    {
        explicit SearchKeys (LibraryView& v) : view (v) {}
        bool keyPressed (const juce::KeyPress& key, juce::Component*) override      { return view.pressInSearch (key); }
        LibraryView& view;
    } searchKeys { *this };

    std::vector<std::unique_ptr<Button>> chips;
    SoundList list;
    PreviewBar bar;
    std::optional<std::vector<juce::File>> projectFiles;
    juce::ThreadPool worker { juce::ThreadPoolOptions().withNumberOfThreads (1).withThreadName ("Library files").withDesiredThreadPriority (juce::Thread::Priority::low) };

    bool pressInSearch (const juce::KeyPress&);
    void queryChanged();
    void relist();
    void updateChips();
    void readProjectFiles();
    void place (const LibraryItem&, bool shouldStay);
    void act (const SoundRow&);
    void addToMenu (const SoundRow&, juce::PopupMenu&);
    void showPreview (const LibraryItem*);
    juce::Rectangle<int> searchArea() const         { return { 8, 38, getWidth() - 16, 26 }; }
    int listTop() const;

    void soundsChanged() override;
    void projectChanged (const commands::Step&) override                { readProjectFiles(); }
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
};
}
