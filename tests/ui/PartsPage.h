#pragma once

#include "ui/controls/CheckBox.h"
#include "ui/controls/Choice.h"
#include "ui/controls/Fader.h"
#include "ui/controls/Knob.h"
#include "ui/controls/Meter.h"
#include "ui/controls/TabBar.h"
#include "ui/devices/ParameterControls.h"
#include "ui/theme/LookAndFeel.h"
#include "ui/theme/TrackColours.h"

namespace daw::test
{
/** Every control and surface on one page, to look at while working on them. */
class PartsPage final : public juce::Component
{
public:
    PartsPage()
    {
        using namespace ui;
        setSize (900, 520);
        const auto add = [this] (juce::Component& c, int x, int y, int width, int height = size::controlHeight) { addAndMakeVisible (c); c.setBounds (x, y, width, height); };

        plain.setLabel ("Quantise");
        active.setToggleState (true, juce::dontSendNotification);
        muted.setToggleState (true, juce::dontSendNotification);
        fixed.setToggleState (true, juce::dontSendNotification);
        fixed.setEnabled (false);
        fixedMode.setSelected (1);
        fixedMode.setEnabled (false);
        locked.setValue (0.5);
        locked.setEnabled (false);
        muted.setOnColour (colour::mute);
        disabled.setEnabled (false);
        add (plain, 24, 38, plain.idealWidth());
        add (active, 212, 38, active.idealWidth() + 6);
        add (disabled, 254, 38, disabled.idealWidth());
        add (muted, 318, 38, muted.idealWidth());

        length.setItems ({ { 1, "1/16" } });
        length.setSelected (1);
        off.setItems ({ { 1, "Other" } });
        off.setSelected (1);
        off.setEnabled (false);
        add (fixed, 440, 478, fixed.idealWidth());
        add (length, 400, 38, 70);
        add (mode, 478, 38, mode.idealWidth());
        add (off, 700, 38, 80);
        mode.setSelected (1);

        int x = 24;
        for (auto* k : { &arc, &middle, &dead, &medium, &panKnob, &levelKnob })
        {
            add (*k, x, 90, 40, 40);
            x += 46;
        }
        arc.setArcColour (trackPalette()[7].colour);
        arc.setValue (0.62);
        arc.setModulation (Knob::Modulation { 0.82, 0.7 });
        middle.setValue (0.35);
        dead.setValue (0.0);
        dead.setEnabled (false);
        medium.setValue (0.8);
        panKnob.setValue (0.42);
        levelKnob.setValue (0.86);

        add (slider, 400, 90, 150, 20);
        add (empty, 400, 114, 150, 20);
        slider.setValue (0.5);
        full.setValue (1.0);
        add (locked, 600, 478, 120, 20);
        add (full, 730, 478, 120, 20);
        add (fixedMode, 494, 478, fixedMode.idealWidth());
        add (check, 700, 90, check.idealWidth(), 20);
        add (unchecked, 700, 112, unchecked.idealWidth(), 20);
        check.setToggleState (true, juce::dontSendNotification);
        add (fader, 830, 40, 24, 118);
        fader.setValue (0.7);
        add (rail, 570, 90, 110, 20);
        rail.setValue (0.6);
        add (field, 570, 114, 110, size::fieldHeight);
        field.setFont (fontFor (TextStyle::body));
        field.setJustification (juce::Justification::centredLeft);
        field.setText ("120.00", false);

        tabs.setSelected (1);
        tabs.setPaneHasFocus (true);
        add (tabs, 24, 440, 400, size::header);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace ui;
        g.fillAll (colour::ground);
        g.setColour (colour::panel);
        g.fillRect (sheet());

        const auto word = [&] (const juce::String& text, juce::Rectangle<float> area, juce::Colour c, TextStyle style = TextStyle::body) { g.setColour (c); drawText (g, text, style, area.toNearestInt(), juce::Justification::centred); };
        const auto title = [&] (const char* text, int x, int y) { g.setColour (colour::text3); drawText (g, text, TextStyle::smallStrong, { x, y, 300, 14 }); };
        title ("Raised: things to press", 24, 16);
        title ("Sunk: things that hold a value", 400, 16);
        title ("Knobs", 24, 72);

        const juce::Rectangle<float> hover (92, 38, 50, 22), press (150, 38, 56, 22);
        drawRaised (g, hover, shade::faceHover, size::radiusControl);
        word ("Hover", hover, colour::text);
        drawSunk (g, press, size::radiusControl, shade::facePress.top);
        word ("Pressed", press, colour::text);

        const juce::Rectangle<int> letters (620, 41, 57, 16);
        drawLetterGroup (g, letters);
        drawLetterToggle (g, letters.withWidth (19), "R", false, colour::record, false, false);
        drawLetterToggle (g, letters.withWidth (19).translated (19, 0), "M", true, colour::mute, false, false);
        drawLetterToggle (g, letters.withWidth (19).translated (38, 0), "S", false, colour::solo, true, false);

        paintMenu (g);
        paintBlocks (g);

        for (int i : { 0, 1 }) drawMeterBar (g, { 860.0f + 6.0f * (float) i, 53, 5, 92 }, i == 0 ? -8.0f : -20.0f, i == 0 ? -2.0f : -14.0f, true);
        drawMeterBar (g, { 440, 450, 152, 7 }, -10.0f, -5.0f, false);
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        ui::drawSheetCorners (g, sheet());
    }

private:
    juce::Rectangle<int> sheet() const      { return getLocalBounds().reduced (ui::size::gutter); }

    void paintMenu (juce::Graphics& g)
    {
        using namespace ui;
        juce::PopupMenu::Options options;
        const juce::Rectangle<int> menu (24, 150, 214, 139);
        drawFloating (g, menu.toFloat());
        auto rest = menu.reduced (5);

        const auto item = [&] (const char* text, const char* key, bool isLit)
        {
            juce::PopupMenu::Item i;
            i.text = text;
            i.itemID = 1;
            i.shortcutKeyDescription = key;
            i.isSeparator = *text == 0;
            getLookAndFeel().drawPopupMenuItemWithOptions (g, rest.removeFromTop (i.isSeparator ? 9 : 24), isLit, i, options);
        };
        item ("Duplicate", "Ctrl+D", false);
        item ("Make unique", "Ctrl+Shift+U", true);
        item ("Split at playhead", "Ctrl+E", false);
        item ("", "", false);
        item ("Mute", "0", false);
        item ("Delete", "Del", false);

        // What a keyboard user sees around a button, and a tooltip.
        const juce::Rectangle<float> focused (30, 312, 52, 22);
        drawRaised (g, focused, shade::face, size::radiusControl);
        drawSolidRing (g, focused.withTrimmedBottom (1.0f).expanded (3.0f), size::radiusControl + 3.0f, colour::on);
        const juce::Graphics::ScopedSaveState state (g);
        g.setOrigin (100, 306);
        getLookAndFeel().drawTooltip (g, "Duplicate pattern\tCtrl+D\nA copy with its own notes", 160, 38);
    }

    void paintBlocks (juce::Graphics& g)
    {
        using namespace ui;
        int x = 270;
        for (auto c : { colour::deep, colour::ground, colour::canvas, colour::recess, colour::grouped, colour::raised, colour::menu, colour::row })
        {
            fillRounded (g, juce::Rectangle<int> (x, 150, 42, 34).toFloat(), c, size::radiusControl);
            x += 50;
        }

        x = 270;
        for (int i = 0; i < 5; ++i)
        {
            const auto& c = TrackColours::of (trackPalette()[(std::size_t) std::array { 0, 1, 0, 8, 4 }[(std::size_t) i]].colour);
            const juce::Rectangle<float> area ((float) x, 200, i == 4 ? 8.0f : 86.0f, 42);
            const bool isMuted = i == 2, isSelected = i == 1;
            drawClip (g, area, isMuted ? colour::mutedClip : c.base, isMuted ? colour::mutedBody : isSelected ? c.bodySelected : c.body, i == 3 ? 0 : clipBandHeight);
            if (isSelected) drawSolidRing (g, area, size::radiusItem);
            if (i < 3) { g.setColour (isMuted ? colour::mutedName : colour::ink); drawText (g, "Pattern", TextStyle::smallStrong, { x + 6, 200, 60, 15 }); }
            if (i < 4) for (int n = 0; n < 4; ++n) drawPill (g, { area.getX() + 6.0f + 18.0f * (float) n, 224.0f + 4.0f * (float) (n % 3), 15.0f, 2.0f }, isMuted ? colour::mutedMark : isSelected ? c.markSelected : c.mark);
            x += 94;
        }

        for (int i = 0; i < 12; ++i)
        {
            const bool isEven = i / 4 % 2 == 0;
            drawStep (g, { 270.0f + 41.0f * (float) i + 4.0f * (float) (i / 4), 256.0f, 39.0f, 22.0f },
                      { trackPalette()[0].colour, i % 3 == 0 ? 127 - i * 9 : 0, i == 9 ? 4 : 1, isEven, i == 1 || i == 3, i == 6 });
        }

        const auto fern = trackPalette()[4].colour;
        for (int i = 0; i < 5; ++i) drawNote (g, { 270.0f + 60.0f * (float) i, 292.0f, i == 4 ? 7.0f : 54.0f, 13.0f }, i == 3 ? TrackColours::of (fern).selected : TrackColours::of (fern).forVelocity (127 - 30 * i), i == 3);

        drawRaised (g, { 270, 320, 160, 27 }, shade::header, size::radiusSheet, topCorners);
        g.setColour (colour::grouped);
        g.fillRect (270, 347, 160, 40);
        drawGroove (g, { 270, 347, 160, 20 });
        drawCornersOver (g, { 270, 320, 160, 67 }, size::radiusSheet, colour::panel, bottomCorners);
        drawSelectRing (g, { 270, 320, 160, 67 }, size::radiusSheet);

        const juce::Rectangle<float> graph (450, 320, 200, 90);
        g.setColour (colour::well);
        g.fillRect (graph);
        juce::Path curve;
        curve.startNewSubPath (450, 360);
        curve.lineTo (540, 360);
        curve.quadraticTo (580, 330, 600, 350);
        curve.lineTo (650, 400);
        const auto orange = trackPalette()[7].colour;
        drawCurve (g, curve, orange, 320, 410);
        drawHandle (g, { 582, 346 }, orange);
        finishWell (g, graph, colour::panel);

        for (int i = 0; i < 12; ++i) drawPill (g, juce::Rectangle<int> (680 + 14 * i, 320, 3, 40).toFloat(), trackPalette()[(std::size_t) i].colour);
        for (int i = 0; i < 12; ++i) drawDot (g, { 681.5f + 14.0f * (float) i, 372.0f }, 7.0f, trackPalette()[(std::size_t) i].colour);
    }

    static ui::ValueSpec named (const char* name)
    {
        ui::ValueSpec spec;
        spec.name = name;
        return spec;
    }

    ui::Button plain { "Quantise", ui::Icon::none, "Quantise", ui::Button::Face::solid }, active { "On", ui::Icon::none, "On", ui::Button::Face::solid },
               disabled { "Disabled", ui::Icon::none, "Disabled", ui::Button::Face::solid }, muted { "Mute", ui::Icon::none, "Mute", ui::Button::Face::solid },
               fixed { "Auto", ui::Icon::none, "Auto", ui::Button::Face::solid };
    ui::Dropdown length { "Length" }, off { "Off" };
    ui::Segmented mode { "Mode", { { ui::Icon::none, "Pattern", "Pattern", {} }, { ui::Icon::none, "Song", "Song", {} } } }, fixedMode { "Mode, fixed", { { ui::Icon::none, "Off", "Off", {} }, { ui::Icon::none, "On", "On", {} } } };
    ui::Knob arc { named ("a"), ui::Knob::Size::large }, middle { named ("b"), ui::Knob::Size::large, true }, dead { named ("c"), ui::Knob::Size::large },
             medium { named ("d"), ui::Knob::Size::medium }, panKnob { named ("e"), ui::Knob::Size::small, true }, levelKnob { named ("f"), ui::Knob::Size::small };
    ui::SliderBar slider { named ("Pan") }, empty { named ("Phase") }, locked { named ("Attack") }, full { named ("Mix") };
    ui::Fader fader { named ("Level"), ui::Fader::Direction::vertical }, rail { named ("Level"), ui::Fader::Direction::horizontal };
    ui::CheckBox check { "Keep the tempo" }, unchecked { "Loop" };
    juce::TextEditor field;
    ui::TabBar tabs { { { ui::Icon::steps, "Steps", "F6" }, { ui::Icon::notes, "Notes", "F7" }, { ui::Icon::mixer, "Mixer", "F9" } } };
};
}
