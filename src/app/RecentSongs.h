#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

namespace daw::app
{
/** The songs that were opened or saved last, newest first. */
class RecentSongs
{
public:
    static constexpr int most = 10;

    RecentSongs();

    /** Tests look at files in their own way. It is called on other threads. */
    std::function<bool (const juce::File&)> exists = [] (const juce::File& file) { return file.existsAsFile(); };
    std::function<void (const juce::String&)> onChanged;            // gets what toText() says

    void add (const juce::File&);
    void clear();

    juce::String toText() const                         { return list.toString(); }
    void fromText (const juce::String& text)            { list.restoreFromString (text); }

    struct Song
    {
        juce::File file;
        juce::String name, folder;                      // the folder only where another song has the same name
        bool isReachable = true;                        // or else its drive hasn't said yet whether it is there
    };

    /** Those that are still there. A drive that is asleep or gone can take minutes to answer, so the message
        thread waits only for a moment, and never twice for the same question. */
    std::vector<Song> songs();

    /** The songs, and a row to clear the list; empty without any. */
    juce::PopupMenu menu (std::function<void (juce::File)> open);

private:
    struct Answers;

    juce::RecentlyOpenedFilesList list;
    std::shared_ptr<Answers> answers;                   // shared with the threads that look, which may outlive this
};
}
