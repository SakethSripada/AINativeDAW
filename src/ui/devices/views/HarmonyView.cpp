#include "HarmonyView.h"
#include "devices/SongKey.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
using namespace dsp::harmony;

namespace
{
constexpr float edge = 14.0f;
constexpr double quietest = -30.0, loudest = 6.0;       // what fits on the stage

std::string idOf (std::size_t voice, Voice parameter)   { return std::string (table[indexOf (voice, parameter)].id); }
}

juce::Point<float> HarmonyStage::placeOf (double pan, double level) const
{
    const double height = (juce::jlimit (quietest, loudest, level) - quietest) / (loudest - quietest);
    return { edge + (float) (pan * 0.005 + 0.5) * ((float) getWidth() - 2 * edge), (float) getHeight() - edge - (float) height * ((float) getHeight() - 2 * edge) };
}

std::vector<DeviceDisplay::Handle> HarmonyStage::handles() const
{
    const auto panAt = [this] (float x)     { return juce::jlimit (-100.0, 100.0, ((double) (x - edge) / juce::jmax (1.0f, (float) getWidth() - 2 * edge) - 0.5) * 200.0); };
    const auto levelAt = [this] (float y)   { return juce::jlimit (quietest, loudest, quietest + (loudest - quietest) * (double) ((float) getHeight() - edge - y) / juce::jmax (1.0f, (float) getHeight() - 2 * edge)); };
    std::vector<Handle> result { { "Lead", placeOf (0, value ("lead")), {}, { "lead", levelAt } } };

    for (std::size_t v = 0; v < numVoices; ++v)
        if (device.isOn (::daw::ui::idOf (v, on)))
            result.push_back ({ "Voice " + juce::String (v + 1), placeOf (value (::daw::ui::idOf (v, pan)), value (::daw::ui::idOf (v, level))),
                                { ::daw::ui::idOf (v, pan), panAt }, { ::daw::ui::idOf (v, level), levelAt } });

    return result;
}

void HarmonyStage::draw (juce::Graphics& g)
{
    const PixelGrid grid (g);
    const auto middle = placeOf (0, 0);
    g.setColour (colour::lineSection);
    g.fillRect (grid.down (middle.x, 0.0f, (float) getHeight()));
    g.fillRect (grid.across (0.0f, middle.y, (float) getWidth()));

    const auto drawVoice = [&] (const juce::String& name, juce::Point<float> at, juce::Colour tint)
    {
        g.setColour (tint.withAlpha (0.35f));
        g.fillRect (grid.down (at.x, at.y, (float) getHeight() - at.y));
        g.setColour (colour::text2);
        const bool isRight = at.x > (float) getWidth() - 44.0f;
        drawText (g, name, TextStyle::small, juce::Rectangle<float> (isRight ? at.x - 46.0f : at.x + 8.0f, at.y - 7.0f, 38.0f, 14.0f).toNearestInt(),
                  isRight ? juce::Justification::centredRight : juce::Justification::centredLeft);
    };

    drawVoice ("Lead", placeOf (0, value ("lead")), colour::text2);
    for (std::size_t v = 0; v < numVoices; ++v)
        if (device.isOn (::daw::ui::idOf (v, on)))
            drawVoice (juce::String (v + 1), placeOf (value (::daw::ui::idOf (v, pan)), value (::daw::ui::idOf (v, level))), device.colour());

    g.setColour (colour::text3);
    drawText (g, "Left", TextStyle::small, { 4, getHeight() - 16, 40, 14 });
    drawText (g, "Right", TextStyle::small, { getWidth() - 44, getHeight() - 16, 40, 14 }, juce::Justification::centredRight);
}

//==============================================================================
HarmonyView::HarmonyView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (stage);
    addSwitch ("follow", "Song key");
    for (auto* id : { "mode", "root", "scale", "range" }) addChoice (id);
    addKnobs ({ { "lead", "Lead" }, { "retune", "Retune" }, { "amount", "Tuning" }, { "loosen", "Loosen" }, { "consonants", "Consonants" }, { "output", "Output" } });

    for (std::size_t v = 0; v < numVoices; ++v)
    {
        addSwitch (table[indexOf (v, on)].id, juce::String (v + 1).toRawUTF8());
        for (auto p : { interval, level, pan, formant, detune, dsp::harmony::delay }) addSlider (table[indexOf (v, p)].id, "");
    }

    refresh();
}

void HarmonyView::refresh()
{
    DeviceView::refresh();
    stage.refresh();

    dsp::Transport song;
    if (auto* plugin = device.builtIn()) devices::setKey (song, plugin->edit);
    const auto how = (Mode) device.choice ("mode");
    const bool usesKey = how == steps, usesSong = device.isOn ("follow") && song.keyNotes != 0;
    setUsed ("follow", usesKey);
    for (auto* id : { "root", "scale" }) setUsed (id, usesKey && ! usesSong);

    for (std::size_t v = 0; v < numVoices; ++v)
    {
        const bool isOn = device.isOn (idOf (v, on));
        for (auto p : { interval, level, pan, formant, detune, dsp::harmony::delay }) setUsed (idOf (v, p), isOn && (p != interval || how != played));
    }
}

void HarmonyView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (440).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    auto row = area.removeFromTop (size::controlHeight);
    place ("mode", row.removeFromLeft (112));
    place ("range", row.removeFromRight (84));
    area.removeFromTop (6);
    row = area.removeFromBottom (size::controlHeight);
    place ("follow", row.removeFromLeft (74));
    row.removeFromLeft (size::gap);
    place ("root", row.removeFromLeft (56));
    row.removeFromLeft (size::gap);
    place ("scale", row.removeFromLeft (juce::jmin (130, row.getWidth())));
    area.removeFromBottom (6);
    stage.setBounds (area);

    constexpr int first = 26;
    constexpr std::pair<Voice, const char*> columns[] { { interval, "Interval" }, { level, "Level" }, { pan, "Pan" }, { formant, "Formant" }, { detune, "Detune" }, { dsp::harmony::delay, "Delay" } };
    auto names = right.removeFromTop (headingHeight).withTrimmedLeft (first + size::gap);
    const int step = (names.getWidth() + size::gap) / 6;
    for (int i = 0; i < 6; ++i) addHeading (columns[i].second, names.withX (names.getX() + i * step).withWidth (step - size::gap));

    for (std::size_t v = 0; v < numVoices; ++v)
    {
        auto line = right.removeFromTop (size::controlHeight);
        right.removeFromTop (8);
        place (idOf (v, on), line.removeFromLeft (first));
        line.removeFromLeft (size::gap);
        for (int i = 0; i < 6; ++i)
            place (idOf (v, columns[i].first), line.withX (line.getX() + i * step).withWidth (step - size::gap).withSizeKeepingCentre (step - size::gap, ParameterSlider::height));
    }

    addHeading ("All voices", right.removeFromTop (headingHeight));
    placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), { "lead", "retune", "amount", "loosen", "consonants", "output" });
}
}
