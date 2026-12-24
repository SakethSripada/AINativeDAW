#pragma once

#include "sampled/Packs.h"
#include "ui/theme/Text.h"
#include "ui/theme/Theme.h"

namespace daw::ui
{
/** Who made the recorded instruments, as their licenses ask. The text can be selected and copied. */
class CreditsPanel final : public juce::Component
{
public:
    static constexpr int idealWidth = 640, idealHeight = 420;

    CreditsPanel()
    {
        text.setMultiLine (true);
        text.setReadOnly (true);
        text.setCaretVisible (false);
        text.setFont (fontFor (TextStyle::body));
        text.setTitle ("Sound credits");
        text.setText (contents(), false);
        addAndMakeVisible (text);
        setSize (idealWidth, idealHeight);
    }

    static juce::String contents()
    {
        const auto credits = juce::String::fromUTF8 (sampled::creditsText().c_str());
        if (credits.isEmpty()) return "No recorded instruments are installed.";
        return "These people recorded the instruments. For this program the recordings were shortened, compressed and made equally loud. "
               "The full licenses are in the folder of each sound pack.\n\n" + credits;
    }

    void paint (juce::Graphics& g) override             { g.fillAll (colour::panel); }
    void resized() override                             { text.setBounds (getLocalBounds().reduced (size::inset)); }

private:
    juce::TextEditor text;
};
}
