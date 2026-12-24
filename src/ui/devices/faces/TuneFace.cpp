#include "TuneFace.h"
#include "devices/SongKey.h"

namespace daw::ui
{
namespace
{
constexpr std::pair<const char*, const char*> notes[] { { "noteC", "C" }, { "noteCs", "C#" }, { "noteD", "D" }, { "noteDs", "D#" }, { "noteE", "E" }, { "noteF", "F" },
                                                       { "noteFs", "F#" }, { "noteG", "G" }, { "noteGs", "G#" }, { "noteA", "A" }, { "noteAs", "A#" }, { "noteB", "B" } };
}

TuneFace::TuneFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (trace);
    addAndMakeVisible (keys);
    addSwitch ("follow", "Song's key");
    for (auto* id : { "root", "scale" }) addChoice (id);
    addChoice ("engine", "Engine");
    addChoice ("range", "Voice");
    addChoice ("played", "Played notes");
    for (auto& [id, name] : notes) addSwitch (id, juce::String (name).replace ("#", juce::String::fromUTF8 ("\xe2\x99\xaf")).toRawUTF8());
    for (auto& c : all()) if (auto* s = dynamic_cast<ParameterSwitch*> (c.get())) s->setOnColor (device.color());
    addKnobs ({ { "retune", "Retune" }, { "amount", "Amount" }, { "humanize", "Humanize" }, { "flex", "Leaves alone" },
                { "transpose", "Transpose" }, { "formant", "Throat" }, { "reference", "A is at" }, { "mix", "Mix" },
                { "vibrato", "Vibrato" }, { "vibratoRate", "Speed" }, { "vibratoDelay", "Begins after" } });
    keys.refresh();                                     // a click counts also before the first frame
}

void TuneFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        const int more = size.y - 300;
        put ("follow", { 8, 36, 80, 22 });
        put ("root", { 94, 36, 56, 22 });
        put ("scale", { 156, 36, 134, 22 });
        put ("range", { size.x - 158, 36, 150, 22 });
        putComponent (trace, { 8, 64, size.x - 16, 118 + more });
        putComponent (keys, { 8, 187 + more, size.x - 16, 24 });
        putKnobs ({ 8, 270 + more, size.x - 16, 0 }, Knob::Size::medium, { "retune", "amount", "humanize", "flex", "transpose", "formant", "mix" });
        return;
    }

    put ("follow", { 12, 48, 92, 24 });
    put ("root", { 112, 48, 62, 24 });
    put ("scale", { 182, 48, 160, 24 });
    put ("engine", { 480, 48, 160, 24 });
    put ("range", { 660, 48, 168, 24 });

    if (page == Page::simple)
    {
        putComponent (trace, { 12, 80, 816, 238 });
        putComponent (keys, { 12, 324, 816, 26 });
        putKnob ("retune", 72, 466, Knob::Size::hero, 110);
        putKnobs ({ 140, 466, 688, 0 }, Knob::Size::large, { "amount", "humanize", "flex", "transpose", "formant", "vibrato" });
        return;
    }

    putComponent (trace, { 12, 80, 816, 174 });
    for (int i = 0; i < 12; ++i) put (notes[i].first, { 12 + i * 68, 260, 66, 24 });

    putGroup ({ 12, 294, 450, 98 }, "How hard");
    putKnobs ({ 16, 363, 442, 0 }, Knob::Size::normal, { "retune", "amount", "humanize", "flex" });
    putGroup ({ 472, 294, 356, 98 }, "Added vibrato");
    putKnobs ({ 476, 363, 348, 0 }, Knob::Size::normal, { "vibrato", "vibratoRate", "vibratoDelay" });
    putGroup ({ 12, 402, 450, 92 }, "Voice");
    putKnobs ({ 16, 470, 442, 0 }, Knob::Size::normal, { "transpose", "formant", "reference" });
    putGroup ({ 472, 402, 356, 92 }, "Notes that are held");
    put ("played", { 484, 438, 230, 24 });
}

/** Some are set in the picture. */
bool TuneFace::isOnSimplePage (std::string_view id, const std::vector<std::string>& shown) const
{
    return id.starts_with ("note") || DeviceFace::isOnSimplePage (id, shown);
}

void TuneFace::refresh()
{
    DeviceFace::refresh();
    keys.refresh();

    dsp::Transport song;
    if (auto* plugin = device.builtIn()) devices::setKey (song, plugin->edit);
    const bool usesSong = device.isOn ("follow") && song.keyNotes != 0;
    for (auto* id : { "root", "scale" }) setUsed (id, ! usesSong);
    for (auto* id : { "vibratoRate", "vibratoDelay" }) setUsed (id, device.value ("vibrato") > 0.0f);
    const int inKey = notesOfKey (device);
    for (int i = 0; i < 12; ++i) setUsed (notes[i].first, (inKey >> i & 1) != 0);

    // The live way reads the sound faster or slower, and the vowels move with the pitch.
    setUsed ("formant", device.choice ("engine") == dsp::tune::naturalEngine);
}
}
