#include "FileDialog.h"

namespace daw::ui
{
namespace
{
/** The only text that can be edited in JUCE's window; the path above it is a menu. */
juce::TextEditor* findNameField (juce::Component& parent)
{
    for (auto* child : parent.getChildren())
    {
        if (dynamic_cast<juce::ComboBox*> (child) != nullptr) continue;
        if (auto* editor = dynamic_cast<juce::TextEditor*> (child); editor != nullptr && ! editor->isReadOnly()) return editor;
        if (auto* editor = findNameField (*child)) return editor;
    }

    return nullptr;
}
}

FileDialog::~FileDialog()       { juce::Desktop::getInstance().removeFocusChangeListener (this); }

/** The window manager activates JUCE's window some time after it opens, and JUCE then gives the
    focus to the window, where typing does nothing. */
void FileDialog::globalFocusChanged (juce::Component* focused)
{
    fprintf (stderr, "FOCUS %s\n", focused ? typeid (*focused).name() : "none");
    if (auto* window = dynamic_cast<juce::FileChooserDialogBox*> (focused))
        if (auto* name = findNameField (*window))
            name->grabKeyboardFocus();
}

void FileDialog::open (const juce::String& title, Kind kind, const juce::String& pattern, Chosen chosen, const juce::File& start)
{
    chooser = std::make_unique<juce::FileChooser> (title, start != juce::File() ? start : LastFolders::get().of (kind), pattern);
    launch (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, kind, [chosen = std::move (chosen)] (auto& files) { chosen (files[0]); });
}

void FileDialog::openSeveral (const juce::String& title, Kind kind, const juce::String& pattern, std::function<void (const juce::Array<juce::File>&)> chosen)
{
    chooser = std::make_unique<juce::FileChooser> (title, LastFolders::get().of (kind), pattern);
    launch (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems, kind, std::move (chosen));
}

void FileDialog::save (const juce::String& title, Kind kind, const juce::File& suggestion, const juce::String& pattern, Chosen chosen)
{
    chooser = std::make_unique<juce::FileChooser> (title, suggestion, pattern);
    launch (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, kind,
            [chosen = std::move (chosen)] (auto& files) { chosen (files[0]); });
}

void FileDialog::chooseFolder (const juce::String& title, Chosen chosen, const juce::File& start)
{
    chooser = std::make_unique<juce::FileChooser> (title, start != juce::File() ? start : juce::File::getSpecialLocation (juce::File::userHomeDirectory));
    launch (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, {}, [chosen = std::move (chosen)] (auto& folders) { chosen (folders[0]); });
}

void FileDialog::launch (int flags, std::optional<Kind> kind, std::function<void (const juce::Array<juce::File>&)> chosen)
{
    juce::Desktop::getInstance().addFocusChangeListener (this);
    chooser->launchAsync (flags, [this, kind, chosen = std::move (chosen)] (const juce::FileChooser& c)
    {
        juce::Desktop::getInstance().removeFocusChangeListener (this);
        const auto files = c.getResults();
        if (files.isEmpty()) return;
        if (kind) LastFolders::get().set (*kind, files[0].getParentDirectory());
        chosen (files);
    });
}
}
