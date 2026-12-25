#include "OwnFile.h"
#include "devices/DevicePlugin.h"
#include "ui/support/PointerMenu.h"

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
    menu.addItem ("Open a file...", [this] { fileDialog.open (title, FileDialog::Kind::samples, FileDialog::audioFiles, [this] (juce::File file) { set (file.getFullPathName()); }); });
    menu.addItem ("Back to the built-in " + juce::String (builtIn), shown.isNotEmpty(), false, [this] { set ("none"); });
    menu.showMenuAsync (menuAtPointer().withMinimumWidth (180).withStandardItemHeight (24).withDeletionCheck (owner));
}

bool OwnFile::canRead (const juce::StringArray& files)
{
    return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3");
}
}
