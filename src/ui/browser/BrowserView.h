#pragma once

#include "ui/browser/BrowserTree.h"
#include "ui/browser/PreviewStrip.h"
#include "ui/controls/SearchField.h"
#include "ui/support/Pane.h"

namespace daw::ui
{
/** Finds sounds, devices and presets, plays them and gives them to the views that they are
    dragged to. */
class BrowserView final : public Pane, private juce::ListBoxModel, private library::SoundLibrary::Listener, private commands::Session::Listener, private juce::ChangeListener
{
public:
    static constexpr int usualWidth = 232, narrowest = 180, widest = 400;

    /** What stays when another project is opened. */
    struct State
    {
        bool isOpen = true;
        int width = usualWidth;
        std::set<juce::String> openBranches { "sounds", "folders" };
        PreviewStrip::Settings preview;
    };

    /** What the application gives it. All of it must outlive the view. */
    struct Host
    {
        library::SoundLibrary& sounds;
        SoundPlayer& player;
        State& state;
        std::function<void (std::function<void (juce::File)>)> chooseFolder;
        std::function<void()> locateMissing;
    };

    BrowserView (Workspace&, Host);
    ~BrowserView() override;

    juce::ListBox& rows()                   { return list; }
    BrowserTree& contents()                 { return tree; }
    PreviewStrip& previewStrip()            { return preview; }
    void searchFor (const juce::String& text);

    /** Down goes from the words to the first thing they found, and plays it. */
    bool pressInSearch (const juce::KeyPress&);
    void addFolder (const juce::File&);

    /** Puts the keyboard in the search field. */
    void startSearch()                      { search.grabKeyboardFocus(); search.selectAll(); }

    bool stepBack() override;
    bool keyPressed (const juce::KeyPress&) override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

private:
    Workspace& workspace;
    Host host;
    BrowserTree tree;
    SearchField search { "Search the browser", "Search sounds, devices, files" };

    struct SearchKeys final : public juce::KeyListener
    {
        explicit SearchKeys (BrowserView& v) : view (v) {}
        bool keyPressed (const juce::KeyPress& key, juce::Component*) override      { return view.pressInSearch (key); }
        BrowserView& view;
    } searchKeys { *this };

    std::vector<std::unique_ptr<Button>> chips;

    /** Carries only the name while a row is dragged, so that the place under it can be seen. */
    struct List final : public juce::ListBox
    {
        using ListBox::ListBox;
        juce::ScaledImage createSnapshotOfRows (const juce::SparseSet<int>&, int& x, int& y) override;
    } list { "Sounds, devices and files", this };

    PreviewStrip preview;
    std::optional<std::vector<juce::File>> projectFiles;
    bool wasJustSelected = false;
    int lastSelected = -1;
    juce::ThreadPool worker { juce::ThreadPoolOptions().withNumberOfThreads (1).withThreadName ("Browser files").withDesiredThreadPriority (juce::Thread::Priority::low) };

    void rebuild();
    void changeRows (const std::function<void()>& change);
    void queryChanged();
    void updateChips();
    void layoutChips();
    void readProjectFiles();
    void open (int row);
    std::optional<BrowserItem> itemAt (int row) const;
    bool hear (int row);
    void place (int row);
    void showMenu (int row);
    void showPreview (bool shouldShow);
    void beginDrag (const BrowserItem&);
    void hearFirst();
    juce::Rectangle<int> searchArea() const         { return { 8, 8, getWidth() - 16, 26 }; }

    int getNumRows() override                       { return (int) tree.rows().size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool isSelected) override;
    juce::Component* refreshComponentForRow (int row, bool isSelected, juce::Component* existing) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void backgroundClicked (const juce::MouseEvent&) override       { list.deselectAllRows(); }
    void selectedRowsChanged (int lastRow) override;
    void returnKeyPressed (int row) override;
    juce::var getDragSourceDescription (const juce::SparseSet<int>&) override;
    juce::String getTooltipForRow (int row) override;
    juce::String getNameForRow (int row) override;

    void soundsChanged() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;    // what is known about plugins
    void projectChanged (const commands::Step&) override            { readProjectFiles(); }
};
}
