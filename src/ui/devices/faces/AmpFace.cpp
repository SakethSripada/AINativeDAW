#include "AmpFace.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
AmpFace::AmpFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    for (auto* c : std::initializer_list<juce::Component*> { &rig, &tubes, &tone, &file }) addAndMakeVisible (c);
    file.onClick = [this] { rig.ownFile().showMenu (*this); };
    addSegments ("model");
    addChoice ("cabinet");
    addSwitch ("bright", "Bright");
    dynamic_cast<ParameterSwitch&> (control ("bright")).setOnColor (device.color());
    addKnobs ({ { "gain", "Gain" }, { "tight", "Tight" }, { "bass", "Bass" }, { "middle", "Middle" }, { "treble", "Treble" }, { "master", "Master" }, { "presence", "Presence" },
                { "depth", "Depth" }, { "sag", "Sag" }, { "gate", "Noise gate" }, { "micPosition", "To the edge" }, { "micDistance", "Distance" }, { "room", "Room" }, { "spread", "Two mics" },
                { "mix", "Mix" } });
}

void AmpFace::layOut (Page page, juce::Point<int> size)
{
    panel = {};

    if (page == Page::docked)
    {
        const int more = size.y - 300;
        rig.setHasLabels (false);
        put ("model", { 8, 36, 350, ParameterSegments::height });
        putComponent (file, { size.x - 32, 36, 24, 24 });
        put ("cabinet", { 368, 37, size.x - 368 - 38, 22 });
        if (more < 200)
        {
            putComponent (rig, { 8, 66, 262, 144 + more });
            putComponent (tone, { 278, 66, size.x - 286, 144 + more });
        }
        else putPair (tone, rig, { 8, 66, size.x - 16, 144 + more }, { 262, 168 });
        putKnobs ({ 8, 270 + more, size.x - 16, 0 }, Knob::Size::medium, { "gain", "bass", "middle", "treble", "presence", "master", "room", "mix" });
        return;
    }

    put ("model", { 12, 48, 420, ParameterSegments::height });
    put ("cabinet", { 652, 48, 164, 24 });
    putComponent (file, { 822, 48, 26, 24 });
    rig.setHasLabels (page == Page::simple);

    if (page == Page::simple)
    {
        putComponent (rig, { 12, 80, 420, 266 });
        putComponent (tubes, { 442, 80, 406, 128 });
        putComponent (tone, { 442, 218, 406, 128 });
        panel = { 12, 356, 836, 138 };
        put ("bright", { 28, 456, 74, 22 });
        putKnobs ({ 116, 459, 724, 0 }, Knob::Size::large, { "gain", "bass", "middle", "treble", "presence", "master" });
    }
    else
    {
        putComponent (rig, { 12, 80, 330, 186 });
        putComponent (tone, { 352, 80, 296, 186 });
        putComponent (tubes, { 658, 80, 190, 186 });
        panel = { 12, 276, 836, 110 };
        put ("bright", { 28, 348, 74, 22 });
        putKnobs ({ 116, 351, 724, 0 }, Knob::Size::medium, { "gain", "tight", "bass", "middle", "treble", "presence", "depth", "master" });
        putGroup ({ 12, 396, 330, 98 }, "Power supply and noise");
        putKnobs ({ 16, 465, 322, 0 }, Knob::Size::normal, { "sag", "gate" });
        putGroup ({ 352, 396, 496, 98 }, "Microphone");
        putKnobs ({ 356, 465, 488, 0 }, Knob::Size::normal, { "micPosition", "micDistance", "room", "spread" });
    }

    panel.translate (0, -windowTop);
}

void AmpFace::refresh()
{
    const double before = tubes.heat();
    DeviceFace::refresh();
    if (tubes.heat() != before && ! panel.isEmpty()) repaint (panel.withWidth (100).withHeight (60));

    const bool hasFile = rig.ownFile().isUsed(), hasCabinet = ! hasFile && device.choice ("cabinet") > 0;
    tone.setHasFile (hasFile);
    setUsed ("cabinet", ! hasFile);
    for (auto* id : { "micPosition", "micDistance", "room", "spread" }) setUsed (id, hasCabinet);
}

void AmpFace::paint (juce::Graphics& g)
{
    DeviceFace::paint (g);
    if (panel.isEmpty()) return;

    // Dark metal in a line of its color, with the lamp that says it is on.
    const auto area = panel.toFloat();
    drawRaised (g, area, { juce::Colour (0xff27241f), juce::Colour (0xff191714) }, size::radiusGroup);
    g.setColour (device.color().withAlpha (0.55f));
    g.drawRoundedRectangle (area.reduced (5.5f), 4.0f, 1.0f);

    const juce::Point<float> lamp { area.getX() + 53.0f, area.getY() + 34.0f };
    const float light = 0.45f + 0.55f * (float) tubes.heat();
    const juce::Colour jewel (0xffff6a3a);
    g.setGradientFill (juce::ColourGradient (jewel.withAlpha (0.45f * light), lamp, jewel.withAlpha (0.0f), lamp.translated (24.0f, 0.0f), true));
    g.fillEllipse (juce::Rectangle<float> (48.0f, 48.0f).withCentre (lamp));
    g.setColour (juce::Colour (0xffaaa396));
    g.fillEllipse (juce::Rectangle<float> (21.0f, 21.0f).withCentre (lamp));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffd2a0).interpolatedWith (jewel, 1.0f - light), lamp.translated (-2.0f, -3.0f), jewel.darker (0.9f), lamp.translated (8.0f, 8.0f), true));
    g.fillEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre (lamp));
    g.setColour (juce::Colours::white.withAlpha (0.5f));
    g.fillEllipse (juce::Rectangle<float> (4.0f, 3.0f).withCentre (lamp.translated (-2.5f, -4.0f)));
}
}
