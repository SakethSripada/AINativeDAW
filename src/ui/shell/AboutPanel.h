#pragma once

#include "ui/controls/Button.h"
#include "ui/theme/Logo.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
/** The program's name, version and license, and where to find more. */
class AboutPanel final : public juce::Component
{
public:
    static constexpr int idealWidth = 420, idealHeight = 300;
    static constexpr const char* website = "https://sakethsripada.github.io/SpritzDAW/";
    static constexpr const char* source = "https://github.com/SakethSripada/SpritzDAW";

    AboutPanel (juce::String versionToShow, std::function<void()> showCredits) : version (std::move (versionToShow))
    {
        for (auto* b : buttons()) addAndMakeVisible (b);
        licenses.setVisible (licenseFile().existsAsFile());
        toWebsite.onClick = [] { juce::URL (website).launchInDefaultBrowser(); };
        toSource.onClick = [] { juce::URL (source).launchInDefaultBrowser(); };
        licenses.onClick = [] { licenseFile().startAsProcess(); };
        credits.onClick = std::move (showCredits);
        setTitle ("About SpritzDAW");
        setSize (idealWidth, idealHeight);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (color::panel);
        auto area = getLocalBounds().withTrimmedTop (28);
        drawLogo (g, area.removeFromTop (84).toFloat());
        area.removeFromTop (16);

        const auto line = [&] (const juce::String& text, TextStyle style, juce::Colour c, int height)
        {
            g.setColour (c);
            drawText (g, text, style, area.removeFromTop (height), juce::Justification::centred);
        };

        line ("SpritzDAW", TextStyle::display, color::text, 28);
        line ("Version " + version, TextStyle::body, color::text2, 22);
        area.removeFromTop (10);
        line ("Free and open source under the GNU AGPL 3.0", TextStyle::body, color::text2, 20);
        line ("Built with JUCE and Tracktion Engine", TextStyle::body, color::text3, 20);
    }

    void resized() override
    {
        constexpr int gap = 8;
        auto row = getLocalBounds().removeFromBottom (52).withTrimmedBottom (24);
        int width = -gap;
        for (auto* b : buttons()) if (b->isVisible()) width += b->idealWidth() + gap;
        row = row.withSizeKeepingCentre (width, row.getHeight());

        for (auto* b : buttons())
        {
            if (! b->isVisible()) continue;
            b->setBounds (row.removeFromLeft (b->idealWidth()));
            row.removeFromLeft (gap);
        }
    }

    /** Those of everything that is built in, which cmake/Licenses.cmake collects. Beside the program, or in the resources of a bundle. */
    static juce::File licenseFile()
    {
        const auto folder = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
        const auto beside = folder.getChildFile ("Licenses.txt");
        return beside.existsAsFile() ? beside : folder.getSiblingFile ("Resources/Licenses.txt");
    }

private:
    std::array<Button*, 4> buttons()        { return { &toWebsite, &toSource, &licenses, &credits }; }

    const juce::String version;
    Button toWebsite { "Website", Icon::none, "Website", Button::Face::solid }, toSource { "Source code", Icon::none, "Source code", Button::Face::solid },
           licenses { "Licenses", Icon::none, "Licenses", Button::Face::solid }, credits { "Sound credits", Icon::none, "Sound credits", Button::Face::solid };
};
}
