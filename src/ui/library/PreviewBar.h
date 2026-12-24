#pragma once

#include "ui/controls/Knob.h"
#include "ui/library/Previews.h"
#include "ui/support/Waveforms.h"

namespace daw::ui
{
/** Below a list: what was chosen there, heard as it is or in the song's tempo and key. A range dragged across the
    waveform of a file is the only part that is heard and placed. A sound that a track plays has a short example, and
    what is known about it in words. */
class PreviewBar final : public juce::Component, public HintSource, private FrameClock::Client
{
public:
    static constexpr int height = 126;

    PreviewBar (Workspace&, Previews&);
    ~PreviewBar() override;

    std::function<void (LibraryItem)> onDrag;           // a part is being dragged away

    /** Shows what is heard already. */
    void show (const LibraryItem&);

    /** The thing with the part that is chosen, or nothing. */
    const std::optional<LibraryItem>& item() const      { return shown; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    Workspace& workspace;
    Previews& previews;
    Waveforms waveforms;
    std::optional<LibraryItem> shown;
    Button play { "Play preview", Icon::play, {}, Button::Face::solid }, sync { "Sync", Icon::none, "Sync" };
    Knob volume;
    juce::Rectangle<int> wave;
    int playheadX = -1;
    enum class Press { none, range, item } press = Press::none;

    bool isFile() const                                 { return shown && shown->kind == LibraryItem::Kind::audio; }
    void start();
    double fileSeconds() const;
    double secondsAt (int x) const;
    int xOf (double seconds) const;
    bool isOnPart (juce::Point<int>) const;
    void frame (double) override;
};
}
