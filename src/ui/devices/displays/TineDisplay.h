#pragma once

#include "ui/devices/displays/PlayedNote.h"
#include "ui/devices/displays/SoundingNotes.h"

namespace daw::ui
{
/** What makes the sound of an electric piano, from the side: a hammer that strikes a tine or a reed, the felt that
    stops it, and the pickup before its end. Pickup and hammer are moved in the drawing. Beside it are two cycles of
    what the pickup hears, and its overtones. A note that plays strikes the bar; so does a click. */
class TineDisplay final : public PlayedNote
{
public:
    explicit TineDisplay (ShownDevice& d) : PlayedNote (d, (float) playedKey)       { keepLayers (0.12f); }

    void refresh() override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    static constexpr int playedKey = 48;            // by a click, and in the picture of the sound

private:
    SoundingNotes notes { 9.0 };
    PlayingByMouse player { device };
    juce::Rectangle<float> parts, sound;            // the mechanism on the left and what comes of it on the right

    float unit() const                              { return parts.getHeight() / 200.0f; }      // the drawing is made for this height
    float restY() const                             { return parts.getY() + parts.getHeight() * 0.44f; }
    float blockX() const                            { return parts.getX() + parts.getWidth() * 0.13f; }
    float tipX() const                              { return parts.getX() + parts.getWidth() * 0.67f; }
    float hammerX() const                           { return blockX() + (tipX() - blockX()) * 0.45f; }
    bool isReed() const                             { return device.choice ("model") == 1; }
    juce::Point<float> pickup() const;
    juce::Point<float> hammer() const;              // the top of its head while it rests
    juce::Rectangle<float> bar() const;             // what can be struck
    juce::Rectangle<float> damper() const;

    struct Movement
    {
        float swing = 0.0f, offset = 0.0f, blow = 0.0f;
        bool isHeld = false;
        bool operator== (const Movement&) const = default;
    };
    Movement now;
    Movement movement() const;
    void repaintMoved (const Movement& before);

    std::vector<Handle> handles() const override;
    void press (const juce::MouseEvent&) override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
    void drawHolder (juce::Graphics&) const;
    void drawPickup (juce::Graphics&) const;
    void drawBar (juce::Graphics&) const;
    void drawDamper (juce::Graphics&) const;
    void drawHammer (juce::Graphics&) const;
};
}
