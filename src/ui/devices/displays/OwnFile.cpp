#include "OwnFile.h"
#include "devices/DevicePlugin.h"

namespace daw::ui
{
bool OwnFile::refresh()
{
    const auto* plugin = device.builtIn();
    if (plugin == nullptr || plugin->processor() == nullptr) return false;

    const auto error = toJuce (plugin->dataError (0)), path = toJuce (plugin->dataText (0));
    wrong = error.isNotEmpty();
    const auto now = wrong ? error : path.fromLastOccurrenceOf (juce::File::getSeparatorString(), false, false);
    return std::exchange (shown, now) != now;
}

void OwnFile::showMenu (juce::Component& owner)
{
    juce::PopupMenu menu;
    menu.addItem ("Open a file...", [this]
    {
        chooser = std::make_unique<juce::FileChooser> (title, juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
        {
            if (const auto chosen = c.getResult(); chosen != juce::File()) set (chosen.getFullPathName());
        });
    });
    menu.addItem ("Back to the built-in " + juce::String (builtIn), shown.isNotEmpty(), false, [this] { set ("none"); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24).withDeletionCheck (owner));
}

bool OwnFile::canRead (const juce::StringArray& files)
{
    return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3");
}
}
