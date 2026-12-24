#include "HarmonyFace.h"
#include "devices/SongKey.h"

namespace daw::ui
{
using namespace dsp::harmony;

namespace
{
constexpr std::pair<Voice, const char*> ofVoice[] { { interval, "Sings" }, { level, "Level" }, { pan, "Side" }, { formant, "Throat" }, { detune, "Detune" }, { dsp::harmony::delay, "Late" } };

std::string idOf (std::size_t voice, Voice parameter)   { return std::string (table[indexOf (voice, parameter)].id); }
}

HarmonyFace::HarmonyFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (stage);
    addSwitch ("follow", "Song's key");
    addSegments ("mode");
    for (auto* id : { "root", "scale" }) addChoice (id);
    addChoice ("range", "Voice");
    addKnobs ({ { "lead", "Lead" }, { "retune", "Retune" }, { "amount", "Tuning" }, { "loosen", "Loosen" }, { "consonants", "Consonants" } });

    for (std::size_t v = 0; v < numVoices; ++v)
    {
        addSwitch (table[indexOf (v, on)].id, ("Voice " + std::to_string (v + 1)).c_str());
        for (auto& [p, name] : ofVoice) addSlider (table[indexOf (v, p)].id, name);
    }
    for (auto& c : all()) if (auto* s = dynamic_cast<ParameterSwitch*> (c.get())) s->setOnColor (device.color());
}

void HarmonyFace::layOutVoices (juce::Rectangle<int> area, std::initializer_list<Voice> settings)
{
    const int each = area.getWidth() / (int) numVoices;
    for (std::size_t v = 0; v < numVoices; ++v)
    {
        auto column = area.withX (area.getX() + (int) v * each).withWidth (each).reduced (8, 0);
        put (idOf (v, on), column.removeFromTop (24));
        column.removeFromTop (6);
        for (auto p : settings)
        {
            put (idOf (v, p), column.removeFromTop (ParameterSlider::height));
            column.removeFromTop (4);
        }
    }
}

void HarmonyFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        const int more = size.y - 300;
        put ("mode", { 8, 36, 290, ParameterSegments::height });
        put ("follow", { size.x - 252, 37, 78, 22 });
        put ("root", { size.x - 168, 37, 50, 22 });
        put ("scale", { size.x - 112, 37, 104, 22 });
        if (more >= 200)
        {
            // High enough for the stage to have the whole width, and for every setting of the voices below it.
            putComponent (stage, { 8, 66, size.x - 16, more - 62 });
            layOutVoices ({ 4, 12 + more, size.x - 8, 176 }, { interval, level, pan, formant, detune, dsp::harmony::delay });
            putKnobs ({ 8, 270 + more, size.x - 200, 0 }, Knob::Size::medium, { "lead", "retune", "amount", "loosen", "consonants" });
            put ("range", { size.x - 184, 238 + more, 176, 22 });
            return;
        }
        putComponent (stage, { 8, 66, 264, 226 + more });
        layOutVoices ({ 276, 70, size.x - 280, 130 }, { interval, level, pan });
        putGroup ({ 280, 176 + more, size.x - 288, 116 }, "All voices");
        putKnobs ({ 284, 266 + more, size.x - 296, 0 }, Knob::Size::medium, { "lead", "retune", "amount", "loosen", "consonants" });
        put ("range", { size.x - 172, 182 + more, 158, 22 });
        return;
    }

    put ("mode", { 12, 48, 330, ParameterSegments::height });
    put ("follow", { 360, 48, 92, 24 });
    put ("root", { 460, 48, 62, 24 });
    put ("scale", { 530, 48, 130, 24 });
    put ("range", { 676, 48, 152, 24 });

    if (page == Page::simple)
    {
        putComponent (stage, { 12, 80, 816, 212 });
        for (int v = 0; v < (int) numVoices; ++v) putGroup ({ 12 + v * 204 + 2, 302, 200, 86 }, "");
        layOutVoices ({ 12, 308, 816, 80 }, { interval, level });
        putKnobs ({ 12, 484, 816, 0 }, Knob::Size::large, { "lead", "retune", "amount", "loosen", "consonants" });
        return;
    }

    putComponent (stage, { 12, 80, 816, 134 });
    for (int v = 0; v < (int) numVoices; ++v) putGroup ({ 12 + v * 204 + 2, 224, 200, 186 }, "");
    layOutVoices ({ 12, 230, 816, 180 }, { interval, level, pan, formant, detune, dsp::harmony::delay });
    putGroup ({ 14, 420, 812, 96 }, "All voices");
    putKnobs ({ 16, 488, 808, 0 }, Knob::Size::normal, { "lead", "retune", "amount", "loosen", "consonants" });
}

/** Some are set in the picture. */
bool HarmonyFace::isOnSimplePage (std::string_view id, const std::vector<std::string>& shown) const
{
    return id.ends_with (".pan") || DeviceFace::isOnSimplePage (id, shown);
}

void HarmonyFace::refresh()
{
    DeviceFace::refresh();
    dsp::Transport song;
    if (auto* plugin = device.builtIn()) devices::setKey (song, plugin->edit);
    const auto how = (Mode) device.choice ("mode");
    const bool usesKey = how == dsp::harmony::steps, usesSong = device.isOn ("follow") && song.keyNotes != 0;
    setUsed ("follow", usesKey);
    for (auto* id : { "root", "scale" }) setUsed (id, usesKey && ! usesSong);

    for (std::size_t v = 0; v < numVoices; ++v)
    {
        const bool isOn = device.isOn (idOf (v, on));
        for (auto& [p, name] : ofVoice) setUsed (idOf (v, p), isOn && (p != interval || how != played));
    }
}
}
