#pragma once

#include "devices/Catalog.h"
#include "ui/controls/Knob.h"
#include "ui/theme/DeviceSurface.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Kinds.h"

namespace daw::test
{
/** The faces of all devices, the kinds of sounds and the styles of text on one page, to compare them side by side. */
class LookPage final : public juce::Component
{
public:
    LookPage()      { setSize (1180, 700); }

    void paint (juce::Graphics& g) override
    {
        using namespace ui;
        g.fillAll (color::panel);

        for (int i = 0; auto& type : devices::catalog())
        {
            paintDevice (g, { 12 + i % 7 * 166, 12 + i / 7 * 100, 160, 94 }, type);
            ++i;
        }

        int x = 12;
        for (const auto list : { kindLooks(), placeLooks() })
            for (auto& kind : list)
            {
                g.setColour (kind.color);
                drawIcon (g, kind.icon, { (float) x, 520.0f, 24.0f, 24.0f }, 18.0f);
                g.setColour (color::text2);
                drawText (g, juce::String (kind.name.data(), kind.name.size()), TextStyle::small, { x - 20, 546, 64, 14 }, juce::Justification::centred);
                x += 82;
            }

        x = 12;
        g.setColour (color::text);
        for (auto style : { TextStyle::readout, TextStyle::display, TextStyle::title, TextStyle::strong, TextStyle::body, TextStyle::small, TextStyle::tiny })
        {
            drawText (g, juce::String (juce::CharPointer_UTF8 ("C\xe2\x99\xaf E\xe2\x99\xad G\xe2\x99\xae 1.2 kHz")), style, { x, 576, 170, 28 });
            x += 164;
        }

        x = 12;
        for (auto cap : { Cap::slate, Cap::metal, Cap::bone, Cap::scallop, Cap::candy, Cap::halo, Cap::disc })
            for (int size : { 28, 42, 58 })
            {
                drawKnob (g, juce::Rectangle<int> (x, 624, size, size).toFloat(), 0.7, 0.0, DeviceLook::of ("filter").accent, false, true, cap);
                x += size + 12;
            }
    }

private:
    static void paintDevice (juce::Graphics& g, juce::Rectangle<int> area, const devices::DeviceType& type)
    {
        using namespace ui;
        const auto& look = DeviceLook::of (type.id);
        drawPlate (g, area, look);
        const auto header = area.withHeight (30);
        drawRaised (g, header.toFloat(), look.header(), size::radiusSheet, topCorners);
        drawEmblem (g, juce::Rectangle<int> (area.getX() + 6, area.getY() + 6, 18, 18).toFloat(), look, true);
        g.setColour (color::text);
        drawText (g, juce::String (type.name.data(), type.name.size()), TextStyle::strong, header.withTrimmedLeft (30));

        const auto glass = area.withTrimmedTop (36).withTrimmedBottom (6).withTrimmedLeft (6).withWidth (100);
        drawGlass (g, glass, look);
        juce::Path curve;
        curve.startNewSubPath ((float) glass.getX(), (float) glass.getBottom() - 8.0f);
        curve.cubicTo ((float) glass.getX() + 40.0f, (float) glass.getBottom() - 8.0f, (float) glass.getX() + 40.0f, (float) glass.getY() + 12.0f, (float) glass.getRight(), (float) glass.getY() + 12.0f);
        {
            const juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (glass);
            drawLitCurve (g, curve, look.accent, (float) glass.getY(), (float) glass.getBottom());
        }
        const auto behind = [&] (int y) { return look.plateAt ((float) (y - area.getY()) / (float) area.getHeight()); };
        finishGlass (g, glass, behind (glass.getY()), behind (glass.getBottom()));
        drawKnob (g, juce::Rectangle<int> (area.getRight() - 46, area.getY() + 44, 34, 34).toFloat(), 0.6, 0.0, look.accent, false, true, look.cap);
        drawCornersOver (g, area.toFloat(), size::radiusSheet, color::panel);
    }
};
}
