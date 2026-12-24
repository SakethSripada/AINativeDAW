#pragma once

#include "engine/SoundPlayer.h"
#include "ui/browser/BrowserItem.h"
#include "ui/controls/Knob.h"
#include "ui/support/Waveforms.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Below the browser's list: the sound that was chosen, heard as it is or in the song's tempo
    and key. A range dragged across the waveform is the only part that is heard and placed. */
class PreviewStrip final : public juce::Component, public HintSource, private FrameClock::Client
{
public:
    static constexpr int height = 126;

    /** What stays the same from one project to the next. */
    struct Settings { bool isSynced = true; double volume = -6; };

    PreviewStrip (Workspace&, SoundPlayer&, Settings&);
    ~PreviewStrip() override;

    std::function<void (BrowserItem)> onDrag;           // a part is being dragged away

    /** Shows and plays a sound. */
    void audition (const BrowserItem&);

    /** The sound with the part that is chosen, or nothing. */
    const std::optional<BrowserItem>& item() const      { return shown; }
    bool isSynced() const                               { return settings.isSynced; }
    void stop()                                         { player.stop(); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    Workspace& workspace;
    SoundPlayer& player;
    Settings& settings;
    Waveforms waveforms;
    std::optional<BrowserItem> shown;
    Button play { "Play preview", Icon::play, {}, Button::Face::solid }, sync { "Sync", Icon::none, "Sync" };
    Knob volume;
    juce::Rectangle<int> wave;
    int playheadX = -1;
    enum class Press { none, range, item } press = Press::none;

    void start();
    double fileSeconds() const;
    double secondsAt (int x) const;
    int xOf (double seconds) const;
    bool isOnPart (juce::Point<int>) const;
    void frame (double) override;
};

/** How a sound is heard in time and in tune with the song. */
SoundPlayer::Request requestFor (const Workspace&, const BrowserItem&, bool isSynced, double now);
}
