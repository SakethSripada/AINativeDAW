#include "PluginSearchMenu.h"
#include "commands/PluginLibraryCommands.h"
#include "plugins/PluginLibrary.h"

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

void showPluginSearchMenu (Workspace& w)
{
    auto& library = plugins::PluginLibrary::of (w.session.project().edit().engine);
    juce::PopupMenu menu;
    menu.addItem ("Look for new plugins", ! library.isScanning(), false, [&w] { w.perform<commands::PluginScan> ({}); });
    menu.addItem ("Examine every plugin again", ! library.isScanning(), false, [&w] { w.perform<commands::PluginScan> ({ .again = true }); });
    if (library.isScanning()) menu.addItem ("Stop looking", [&w] { w.perform<commands::PluginScan> ({ .stop = true }); });
    menu.addSeparator();

    menu.addItem ("Also look in a folder...", [&w]
    {
        auto chooser = std::make_shared<juce::FileChooser> ("A folder with plugins");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [safe = juce::WeakReference (&w), chooser] (const juce::FileChooser& c)
        {
            if (safe == nullptr || c.getResult() == juce::File()) return;
            if (safe->perform<commands::PluginFolder> ({ c.getResult().getFullPathName().toStdString() })) safe->perform<commands::PluginScan> ({});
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

    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (200).withStandardItemHeight (24));
}
}
