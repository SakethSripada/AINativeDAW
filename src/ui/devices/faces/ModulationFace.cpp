#include "ModulationFace.h"

namespace daw::ui
{
using namespace dsp::modulation;

namespace
{
std::vector<std::string_view> knobsFor (Type type)
{
    switch (type)
    {
        case Type::chorus:          return { "rate", "depth", "delay", "voices", "spread" };
        case Type::ensemble:
        case Type::dimension:       return { "rate", "depth", "delay", "spread" };
        case Type::flanger:         return { "rate", "depth", "flangerDelay", "feedback", "spread" };
        case Type::phaser:          return { "rate", "center", "range", "stages", "feedback", "spread" };
        case Type::vibrato:         return { "pulseRate", "depth" };
        case Type::tremolo:
        case Type::harmonicTremolo: return { "pulseRate", "depth", "panning" };
        case Type::rotary:          return { "drive", "spread" };
        case Type::doubler:         return { "detune", "delay", "pairs", "spread" };
    }

    return {};
}
}

ModulationFace::ModulationFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (display);
    addAndMakeVisible (typeMenu);
    addSegments ("type");
    addChoice ("shape", "Shape");
    addChoice ("division", "Length");
    addChoice ("pulseDivision", "Pulse");
    addChoice ("speed", "Rotor");
    addSwitch ("sync", "In time");
    addSwitch ("throughZero", "Through zero");
    for (auto* id : { "sync", "throughZero" }) dynamic_cast<ParameterSwitch&> (control (id)).setOnColor (device.color());
    addKnobs ({ { "rate", "Speed" }, { "pulseRate", "Pulse speed" }, { "depth", "Depth" }, { "delay", "Delay" }, { "flangerDelay", "Flanger delay" }, { "voices", "Voices" },
                { "detune", "Detune" }, { "pairs", "Pairs" }, { "center", "Center" }, { "range", "Octaves" }, { "stages", "Stages" }, { "feedback", "Feedback" },
                { "spread", "Sides" }, { "panning", "Panning" }, { "drive", "Drive" },
                { "lowCut", "Low cut" }, { "highCut", "High cut" }, { "age", "Age" }, { "mix", "Mix" } });
}

int ModulationFace::arrangement() const                     { return 4 * device.choice ("type") + 2 * (int) device.isOn ("sync") + (int) device.isOn ("throughZero"); }

bool ModulationFace::uses (std::string_view id) const
{
    const auto type = (Type) device.choice ("type");
    const bool hasRate = type != Type::rotary && type != Type::doubler;
    if (id == "type" || id == "mix")                        return true;
    if (id == "sync")                                       return hasRate;
    if (id == "division" || id == "pulseDivision")          return hasRate && device.isOn ("sync") && usesPulse (type) == (id == "pulseDivision");
    if (id == "shape")                                      return hasRate && type != Type::ensemble && type != Type::dimension;
    if (id == "speed")                                      return type == Type::rotary;
    if (id == "throughZero")                                return type == Type::flanger || type == Type::doubler;
    if (id == "lowCut")                                     return type != Type::rotary;
    if (id == "highCut")                                    return type != Type::tremolo && type != Type::harmonicTremolo;
    if (id == "age")                                        return hasCopies (type) || type == Type::flanger;
    return std::ranges::count (knobsFor (type), id) > 0;
}

void ModulationFace::layOut (Page page, juce::Point<int> size)
{
    arranged = arrangement();
    // Side by side with others of their kind they need their names.
    for (auto* id : { "shape", "division", "pulseDivision", "speed" }) dynamic_cast<ParameterChoice&> (control (id)).setLabelWidth (page == Page::full ? 48 : 0);
    if (page == Page::full) return layOutAll();

    const bool isDocked = page == Page::docked;
    const int y = isDocked ? 36 : 80, h = isDocked ? 22 : 24, more = isDocked ? size.y - 300 : 0;
    int x = isDocked ? 176 : 12;
    if (isDocked) putComponent (typeMenu, { 8, y, 156, h }); else put ("type", { 12, 48, 796, ParameterSegments::height });
    for (auto [id, width] : { std::pair { "shape", 110 }, std::pair { "sync", 66 }, std::pair { "division", 86 }, std::pair { "pulseDivision", 86 }, std::pair { "speed", 110 }, std::pair { "throughZero", 100 } })
        if (uses (id))
        {
            put (id, { x, y, width, h });
            x += width + 8;
        }

    const auto knobs = knobsFor ((Type) device.choice ("type"));
    if (isDocked)
    {
        putComponent (display, { 8, 64, size.x - 16, 146 + more });
        std::vector<std::string_view> all (knobs);
        for (auto* id : { "lowCut", "highCut", "age", "mix" }) if (uses (id)) all.push_back (id);
        const int each = juce::jmin (76, (size.x - 16) / (int) all.size());
        for (std::size_t i = 0; i < all.size(); ++i) putKnob (all[i], 8 + each / 2 + (int) i * each, 270 + more, Knob::Size::medium, each);
        return;
    }

    putComponent (display, { 12, 114, 796, 280 });
    for (std::size_t i = 0; i < knobs.size(); ++i) putKnob (knobs[i], 12 + 66 + (int) i * 132, 486, Knob::Size::large);
}

/** Every setting, also those that the chosen type doesn't use, which are off then. */
void ModulationFace::layOutAll()
{
    put ("type", { 12, 48, 796, ParameterSegments::height });
    putComponent (display, { 12, 80, 796, 130 });

    putGroup ({ 12, 218, 796, 96 }, "Movement");
    putKnobs ({ 16, 287, 380, 0 }, Knob::Size::normal, { "rate", "pulseRate", "depth", "spread", "panning" });
    put ("sync", { 408, 236, 96, 22 });
    put ("shape", { 512, 236, 140, 22 });
    put ("speed", { 660, 236, 140, 22 });
    put ("division", { 512, 270, 140, 22 });
    put ("pulseDivision", { 660, 270, 140, 22 });

    putGroup ({ 12, 322, 480, 96 }, "Copies");
    putKnobs ({ 16, 391, 370, 0 }, Knob::Size::normal, { "delay", "voices", "detune", "pairs", "flangerDelay" });
    put ("throughZero", { 388, 358, 96, 22 });
    putGroup ({ 502, 322, 306, 96 }, "Notches");
    putKnobs ({ 506, 391, 298, 0 }, Knob::Size::normal, { "center", "range", "stages", "feedback" });
    putGroup ({ 12, 426, 796, 92 }, "Tone");
    putKnobs ({ 16, 494, 480, 0 }, Knob::Size::normal, { "age", "lowCut", "highCut", "drive" });
}

void ModulationFace::refresh()
{
    if (arrangement() != arranged && getWidth() > 0) resized();
    DeviceFace::refresh();
    typeMenu.refresh();

    // One voice in the middle has neither a time of its own nor a partner.
    const bool isAlone = device.isOn ("throughZero") && device.choice ("type") == (int) Type::doubler, isSynced = device.isOn ("sync");
    for (int i = 0; i < device.numParameters(); ++i)
    {
        const auto id = device.info (i).id;
        if (id == "bypass" || id == "output" || id == "type") continue;
        const bool isTimed = isSynced && (id == "rate" || id == "pulseRate"), isLeftOut = isAlone && (id == "delay" || id == "detune" || id == "pairs" || id == "spread");
        setUsed (id, uses (id) && ! isTimed && ! isLeftOut);
    }
}
}
