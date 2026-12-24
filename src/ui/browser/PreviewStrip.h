#pragma once

#include "engine/SoundPlayer.h"
#include "library/PresetText.h"
#include "ui/browser/BrowserItem.h"
#include "ui/controls/Knob.h"
#include "ui/support/Waveforms.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Below the browser's list: the sound that was chosen, heard as it is or in the song's tempo
    and key. A range dragged across the waveform is the only part that is heard and placed. A preset is
    played with a short phrase, and has no part to choose. */
class PreviewStrip final : public juce::Component, public HintSource, private FrameClock::Client
{
public:
    static constexpr int height = 126;

    /** What stays the same from one project to the next. */
    struct Settings { bool isSynced = true; double volume = -6; };

    PreviewStrip (Workspace&, SoundPlayer&, Settings&);
    ~PreviewStrip() override;

    std::function<void (BrowserItem)> onDrag;           // a part is being dragged away

    /** Shows and plays a sound, or a preset if one is given. */
    void audition (const BrowserItem&, std::shared_ptr<const presets::Preset> = {}, const juce::String& whyMissing = {});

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
    std::shared_ptr<const presets::Preset> preset;      // what is shown, if it isn't a file
    juce::String missing;                               // why that can't be heard, or empty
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

/** A preset played by itself, next to the project. */
SoundPlayer::Request requestFor (std::shared_ptr<const presets::Preset>);

/** How a sound is heard in time and in tune with the song. */
SoundPlayer::Request requestFor (const Workspace&, const BrowserItem&, bool isSynced, double now);
}
