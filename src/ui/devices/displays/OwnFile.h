#pragma once

#include "ui/devices/ShownDevice.h"
#include "ui/support/FileDialog.h"

namespace daw::ui
{
/** The file of the user's own that a device can play in place of what it has built in: its name to show, what is
    wrong with it, and the ways to choose one. */
class OwnFile
{
public:
    /** `title` is that of the window to choose one in, `builtIn` what plays without a file, in the plural. */
    OwnFile (ShownDevice& d, const char* titleOfChooser, const char* builtInThings) : device (d), title (titleOfChooser), builtIn (builtInThings) {}

    /** True if there is something else to show. */
    bool refresh();

    /** The name of the file, or what is wrong with it; empty without one. */
    const juce::String& text() const                    { return shown; }
    bool isWrong() const                                { return wrong; }
    bool isUsed() const                                 { return shown.isNotEmpty() && ! wrong; }

    /** `owner` is where the menu belongs to. It goes when that does. */
    void showMenu (juce::Component& owner);
    static bool canRead (const juce::StringArray& files);
    void set (const juce::String& path)                 { device.setProperty ("file", path); }

private:
    ShownDevice& device;
    const char* const title;
    const char* const builtIn;
    juce::String shown;
    bool wrong = false;
    FileDialog fileDialog;
};
}
