#include "WavetableFace.h"
#include "dsp/devices/wavetable/Parameters.h"

namespace daw::ui
{
namespace wavetable = dsp::wavetable;

namespace
{
constexpr std::array sourceIds { "osc1.on", "osc2.on", "osc3.on", "sample.on", "grain.on" };
constexpr std::array sourceNames { "Oscillator 1", "Oscillator 2", "Oscillator 3", "Sample", "Grains" };
constexpr std::array choiceIds { "osc1.table", "osc2.table", "osc3.table", "sample.sound", "grain.sound" };
}

WavetableFace::WavetableFace (std::unique_ptr<ShownDevice> d)
    : SynthFace (std::move (d), wavetable::parameterTable(),
                 { { "Oscillators", "Three oscillators that play tables of waves" }, { "Sounds", "A sample, grains, sub and noise" } },
                 { "Envelopes", "The shape of each note, and three more that move other settings" }),
      shape (device, { "env1.delay", "env1.attack", "env1.hold", "env1.decay", "env1.sustain", "env1.release", "env1.attackCurve", "env1.decayCurve" })
{
    for (int i = 0; i < wavetable::numOscillators; ++i) waves[(std::size_t) i] = std::make_unique<TableDisplay> (device, i + 1, &motion);
    waves[3] = std::make_unique<SoundDisplay> (device, SoundDisplay::sample);
    waves[4] = std::make_unique<SoundDisplay> (device, SoundDisplay::grains);
    for (int i = 0; i < (int) filters.size(); ++i) filters[(std::size_t) i] = std::make_unique<SynthFilterCurve> (device, i + 1, &motion);

    for (auto& w : waves) addChildComponent (*w);
    for (auto& f : filters) addChildComponent (*f);
    addAndMakeVisible (shape);
    addAndMakeVisible (keys);
    shape.setTitle ("Shape", "Each note");

    addKnobs ({ { "macro1", "Macro 1" }, { "macro2", "Macro 2" }, { "macro3", "Macro 3" }, { "macro4", "Macro 4" },
                { "macro5", "Macro 5" }, { "macro6", "Macro 6" }, { "macro7", "Macro 7" }, { "macro8", "Macro 8" },
                { "osc1.position", "Wave" }, { "filter1.cutoff", "Brightness" }, { "filter1.resonance", "Bite" }, { "filter1.drive", "Dirt" },
                { "sub.level", "Weight" }, { "env1.attack", "Soft start" }, { "env1.release", "Ring out" }, { "velocity", "Touch" } });
    attachKnobs (*this);
    onModulation = [this] { motion.update(); };
}

SynthFace::Pages WavetableFace::makePart (int part)
{
    Pages pages;
    if ((Own) part == Own::oscillators)
        for (int i = 1; i <= wavetable::numOscillators; ++i) pages.push_back (std::make_unique<OscillatorPage> (device, i));
    else
    {
        for (auto kind : { SoundDisplay::sample, SoundDisplay::grains }) pages.push_back (std::make_unique<SoundPage> (device, kind));
        pages.push_back (std::make_unique<SubAndNoisePage> (device));
    }
    return pages;
}

void WavetableFace::layOutPart (int part, Pages& pages)
{
    if ((Own) part == Own::oscillators)
    {
        putPage (*pages[0], { 12, partTop, 279, partHeight }, "Oscillator 1");
        putPage (*pages[1], { 301, partTop, 279, partHeight }, "Oscillator 2");
        putPage (*pages[2], { 590, partTop, 278, partHeight }, "Oscillator 3");
        return;
    }
    putPage (*pages[0], { 12, partTop, 423, 322 }, "Sample");
    putPage (*pages[1], { 445, partTop, 423, 322 }, "Grains");
    putPage (*pages[2], { 12, partTop + 332, partWidth, 116 }, "Sub and noise");
}

void WavetableFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::full) return layOutParts();

    const bool isDocked = page == Page::docked;
    const int extra = isDocked ? size.y - 300 : 0;
    auto& wave = *waves[(std::size_t) source];
    auto& curve = *filters[(std::size_t) filter];
    if (isDocked)
    {
        putComponent (wave, { 8, 38, 230, 156 + extra });
        putComponent (curve, { 242, 38, 133, 156 + extra });
        putComponent (shape, { 379, 38, 133, 156 + extra });
    }
    else
    {
        putComponent (wave, { 12, 48, 446, 294 });
        putComponent (curve, { 464, 48, 206, 294 });
        putComponent (shape, { 676, 48, 192, 294 });
        putComponent (keys, { 12, 464, 856, 58 });
    }

    const auto row = isDocked ? juce::Rectangle<int> { 8, 264 + extra, size.x - 16, 0 } : juce::Rectangle<int> { 12, 432, 856, 0 };
    const auto knobSize = isDocked ? Knob::Size::medium : Knob::Size::large;
    if (isWithMacros) putKnobs (row, knobSize, { "macro1", "macro2", "macro3", "macro4", "macro5", "macro6", "macro7", "macro8" });
    else              putKnobs (row, knobSize, { "osc1.position", "filter1.cutoff", "filter1.resonance", "filter1.drive", "sub.level", "env1.attack", "env1.release", "velocity" });
}

/** The knobs of the sound, under the names that it gives them. */
void WavetableFace::showNames()
{
    const auto* builtIn = device.builtIn();
    if (builtIn == nullptr) return;
    const auto names = juce::StringArray::fromTokens (toJuce (builtIn->dataText (dsp::polysynth::text::macroNames)), ",", {});
    for (int i = 0; i < dsp::polysynth::numMacros; ++i)
    {
        const auto name = names[i].trim();
        knob ("macro" + std::to_string (i + 1)).setLabel (name.isNotEmpty() ? name : "Macro " + juce::String (i + 1));
    }
}

void WavetableFace::refresh()
{
    SynthFace::refresh();
    showNames();

    namespace s = dsp::polysynth::source;
    const auto isMacro = [] (int id) { return id >= s::macro && id < s::velocity; };
    const bool withMacros = std::ranges::any_of (modulation.list(), [&] (auto& u) { return isMacro (u.connection.source) || isMacro (u.connection.via); });
    const auto found = std::ranges::find_if (sourceIds, [this] (auto* id) { return device.isOn (id); });
    const int nowSource = found != sourceIds.end() ? (int) (found - sourceIds.begin()) : 0;
    const int nowFilter = ! device.isOn ("filter1.on") && device.isOn ("filter2.on") ? 1 : 0;
    if (withMacros != isWithMacros || nowSource != source || nowFilter != filter)
    {
        isWithMacros = withMacros;
        source = nowSource;
        filter = nowFilter;
        resized();
    }

    const auto nameOf = [this] (std::string_view id) { return toJuce (device.info (device.indexOf (id)).choices[(std::size_t) device.choice (id)]); };
    const auto place = (std::size_t) source;
    const auto* table = dynamic_cast<const TableDisplay*> (waves[place].get());
    const auto* recorded = dynamic_cast<const SoundDisplay*> (waves[place].get());
    const bool isOwn = table != nullptr ? table->isOwn() : recorded != nullptr && recorded->isOwn();     // which has a caption
    waves[place]->setTitle (sourceNames[place], isOwn ? juce::String() : nameOf (choiceIds[place]));
    const auto prefix = "filter" + std::to_string (filter + 1) + ".";
    filters[(std::size_t) filter]->setTitle ("Filter", device.isOn (prefix + "on") ? nameOf (prefix + "type") : juce::String ("Off"));

    for (auto* id : { "filter1.cutoff", "filter1.resonance", "filter1.drive" }) setUsed (id, device.isOn ("filter1.on"));
    setUsed ("osc1.position", device.isOn ("osc1.on"));
}
}
