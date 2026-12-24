#pragma once

#include "dsp/devices/mallet/MalletModels.h"
#include "ui/devices/displays/PlayedNote.h"
#include "ui/devices/displays/SoundingNotes.h"

namespace daw::ui
{
/** What is struck or plucked, drawn as what it is, with the mallet or finger where it strikes: along the body for the
    place, up and down for how hard it is. Below are the shape in which the body bends there, and the tones of a note.
    Notes that play strike it, and so does a click on the body. */
class StrikeDisplay final : public PlayedNote
{
public:
    explicit StrikeDisplay (ShownDevice& d) : PlayedNote (d, (float) playedKey)     { keepLayers (0.13f); }

    void refresh() override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    static constexpr int playedKey = 60;

private:
    SoundingNotes notes { 6.0 };
    PlayingByMouse player { device };
    juce::Rectangle<float> scene, tones;

    dsp::mallet::Shape shape() const                { return dsp::mallet::buildOf (device.choice ("model")).shape; }
    bool isString() const                           { return shape() == dsp::mallet::Shape::string; }
    float unit() const                              { return juce::jmin (scene.getHeight() / 170.0f, scene.getWidth() / 420.0f); }
    float bodyY() const                             { return scene.getY() + scene.getHeight() * 0.60f; }
    float middle() const                            { return scene.getCentreX(); }
    float reach() const                             { return scene.getWidth() * 0.40f; }

    /** From the middle (0) to the end (1). A tine is held at one end and struck at the other. */
    float xAt (float position) const;
    float positionAt (float x) const;
    juce::Point<float> head() const;                // of the mallet, while it rests
    juce::Rectangle<float> body() const;            // what a click strikes

    struct Movement { float swing = 0.0f, offset = 0.0f, blow = 0.0f; };
    Movement movement() const;

    std::vector<Handle> handles() const override;
    void press (const juce::MouseEvent&) override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
    void drawBar (juce::Graphics&, const Movement&) const;
    void drawTine (juce::Graphics&, const Movement&) const;
    void drawRound (juce::Graphics&, const Movement&) const;
    void drawString (juce::Graphics&, const Movement&) const;
    void drawMallet (juce::Graphics&, const Movement&) const;
    void drawTubes (juce::Graphics&) const;
};
}
