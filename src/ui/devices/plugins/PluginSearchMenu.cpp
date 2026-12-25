#include "PluginSearchMenu.h"
#include "commands/PluginLibraryCommands.h"
#include "plugins/PluginLibrary.h"
#include "ui/support/FileDialog.h"
#include "ui/support/PointerMenu.h"

namespace daw::ui
{
juce::String pluginStatus (Workspace& w)
{
    const auto& library = plugins::PluginLibrary::of (w.session.project().edit().engine);
    if (! library.isScanning()) return {};
    const auto now = library.progress();
    const auto name = juce::File::createFileWithoutCheckingPath (now.current).getFileNameWithoutExtension();
    return "Looking for plugins, " + juce::String (juce::roundToInt (now.done * 100.0f)) + "%" + (name.isEmpty() ? juce::String() : ", " + name);
}

juce::PopupMenu pluginSearchMenu (Workspace& w)
{
    auto& library = plugins::PluginLibrary::of (w.session.project().edit().engine);
    juce::PopupMenu menu;
    menu.addItem ("Look for new plugins", ! library.isScanning(), false, [&w] { w.perform<commands::PluginScan> ({}); });
    menu.addItem ("Examine every plugin again", ! library.isScanning(), false, [&w] { w.perform<commands::PluginScan> ({ .again = true }); });
    if (library.isScanning()) menu.addItem ("Stop looking", [&w] { w.perform<commands::PluginScan> ({ .stop = true }); });
    menu.addSeparator();

    menu.addItem ("Also look in a folder...", [&w]
    {
        auto dialog = std::make_shared<FileDialog>();           // which goes with its answer
        dialog->chooseFolder ("A folder with plugins", [safe = juce::WeakReference (&w), dialog] (juce::File folder)
        {
            if (safe != nullptr && safe->perform<commands::PluginFolder> ({ folder.getFullPathName().toStdString() })) safe->perform<commands::PluginScan> ({});
        });
    });

    for (int i = 0; i < library.userFolders().getNumPaths(); ++i)
        menu.addItem (library.userFolders()[i].getFullPathName(), true, true, [&w, path = library.userFolders()[i].getFullPathName()] { w.perform<commands::PluginFolder> ({ path.toStdString(), false }); });

    if (const auto blocked = library.blocked(); ! blocked.empty())
    {
        juce::PopupMenu list;
        for (auto& b : blocked)
        {
            juce::PopupMenu::Item item (b.name + " (" + b.format + ") " + juce::String (b.explanation()));
            item.action = [&w, file = b.file] { w.perform<commands::PluginRetry> ({ file.toStdString() }); };
            list.addItem (std::move (item));
        }

        menu.addSeparator();
        menu.addSectionHeader ("Choose one to try it again");
        menu.addSubMenu (juce::String (blocked.size()) + " blocked", list);
    }

    return menu;
}

void showPluginSearchMenu (Workspace& w)
{
    pluginSearchMenu (w).showMenuAsync (menuAtPointer().withMinimumWidth (200).withStandardItemHeight (24));
}
}
