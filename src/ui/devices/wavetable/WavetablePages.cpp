#include "WavetablePages.h"
#include "dsp/synth/SynthParameters.h"

namespace daw::ui
{
void PrefixedPage::placeRow (juce::Rectangle<int> row, std::initializer_list<const char*> names)
{
    const int each = row.getWidth() / (int) names.size();
    for (auto* name : names)
    {
        const auto cell = row.removeFromLeft (each);
        place (id (name), cell.withSizeKeepingCentre (juce::jmin (each, 72), ParameterKnob::cellHeight).withY (row.getY()));
    }
}

//==============================================================================
OscillatorPage::OscillatorPage (ShownDevice& d, int number) : PrefixedPage (d, "osc" + std::to_string (number) + "."), table (d, number)
{
    addAndMakeVisible (table);
    addAndMakeVisible (tableMenu);
    tableMenu.onClick = [this] { table.showMenu(); };
    addSwitch (id ("on"), "On");
    for (auto* name : { "table", "modSource" }) addChoice (id (name));
    for (auto [name, label] : { std::pair { "warpMode", "Warp" }, std::pair { "modMode", "Mod" } })
    {
        addChoice (id (name), label);
        dynamic_cast<ParameterChoice&> (control (id (name))).setLabelWidth (34);
    }
    addChoice (id ("route"), "To");
    for (auto [name, label] : { std::pair { "position", "Position" }, std::pair { "warp", "Warp" }, std::pair { "modAmount", "Mod" }, std::pair { "level", "Level" },
                                std::pair { "octave", "Octave" }, std::pair { "semitones", "Semi" }, std::pair { "fine", "Fine" },
                                std::pair { "unison", "Unison" }, std::pair { "detune", "Detune" }, std::pair { "blend", "Blend" }, std::pair { "spread", "Spread" } }) addKnob (name, label);
    for (auto [name, label] : { std::pair { "pan", "Pan" }, std::pair { "phase", "Phase" }, std::pair { "randomPhase", "Random" },
                                std::pair { "detuneCurve", "Curve" }, std::pair { "positionSpread", "Pos spread" }, std::pair { "warpSpread", "Warp spread" } }) addSlider (id (name), label);
}

void OscillatorPage::refresh()
{
    ControlGroup::refresh();
    table.refresh();
    setUsed (id ("table"), ! table.isOwn());

    const bool isWarped = device.choice (id ("warpMode")) != 0, isModulated = device.choice (id ("modMode")) != 0, isThick = device.value (id ("unison")) > 1.5f;
    setUsed (id ("warp"), isWarped);
    for (auto* name : { "modAmount", "modSource" }) setUsed (id (name), isModulated);
    for (auto* name : { "detune", "blend", "spread", "detuneCurve", "positionSpread" }) setUsed (id (name), isThick);
    setUsed (id ("warpSpread"), isThick && isWarped);
}

/** In a column. */
void OscillatorPage::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (size::controlHeight);
    place (id ("on"), top.removeFromLeft (34));
    top.removeFromLeft (size::gap);
    tableMenu.setBounds (top.removeFromRight (size::controlHeight + 4).withTrimmedLeft (4));
    place (id ("table"), top);
    area.removeFromTop (4);

    // From the bottom up, so that the drawing gets what is left.
    for (auto [left, right] : { std::pair { "positionSpread", "warpSpread" }, std::pair { "randomPhase", "detuneCurve" }, std::pair { "pan", "phase" } })
    {
        shareRow (area.removeFromBottom (18).withTrimmedBottom (2), { id (left), id (right) });
        area.removeFromBottom (1);
    }
    area.removeFromBottom (4);
    placeRow (area.removeFromBottom (ParameterKnob::cellHeight), { "unison", "detune", "blend", "spread" });
    area.removeFromBottom (2);
    placeRow (area.removeFromBottom (ParameterKnob::cellHeight), { "octave", "semitones", "fine", "level" });
    area.removeFromBottom (4);
    shareRow (area.removeFromBottom (size::controlHeight), { id ("modMode"), id ("modSource") });
    area.removeFromBottom (4);
    shareRow (area.removeFromBottom (size::controlHeight), { id ("warpMode"), id ("route") });
    area.removeFromBottom (4);
    placeRow (area.removeFromBottom (ParameterKnob::cellHeight), { "position", "warp", "modAmount" });
    area.removeFromBottom (4);
    table.setBounds (area);
}

//==============================================================================
SoundPage::SoundPage (ShownDevice& d, SoundDisplay::Kind k) : PrefixedPage (d, k == SoundDisplay::sample ? "sample." : "grain."), kind (k), sound (d, k)
{
    addAndMakeVisible (sound);
    addAndMakeVisible (soundMenu);
    soundMenu.onClick = [this] { sound.showMenu(); };
    addSwitch (id ("on"), "On");
    addChoice (id ("sound"));
    addChoice (id ("route"), "To");
    addKnob ("level", "Level");
    addKnob ("pan", "Pan");

    if (kind == SoundDisplay::sample)
    {
        for (auto [name, label] : { std::pair { "start", "Start" }, std::pair { "octave", "Octave" }, std::pair { "semitones", "Semi" }, std::pair { "fine", "Fine" } }) addKnob (name, label);
        addChoice (id ("mode"), "Play");
        addSwitch (id ("reverse"), "Reverse");
        for (auto [name, label] : { std::pair { "loopStart", "Loop start" }, std::pair { "loopEnd", "Loop end" }, std::pair { "loopFade", "Loop fade" } }) addSlider (id (name), label);
    }
    else
    {
        for (auto [name, label] : { std::pair { "position", "Position" }, std::pair { "scan", "Scan" }, std::pair { "size", "Size" }, std::pair { "density", "Density" },
                                    std::pair { "scatter", "Scatter" }, std::pair { "pitchSpread", "Pitch +/-" } }) addKnob (name, label);
        for (auto [name, label] : { std::pair { "octave", "Octave" }, std::pair { "semitones", "Semi" }, std::pair { "fine", "Fine" }, std::pair { "reverse", "Reverse" },
                                    std::pair { "width", "Width" }, std::pair { "shape", "Shape" } }) addSlider (id (name), label);
    }

    addSlider (id ("keyTracking"), "Key track");
    addSlider (id ("root"), "Root");
}

void SoundPage::refresh()
{
    ControlGroup::refresh();
    sound.refresh();
    setUsed (id ("sound"), ! sound.isOwn());
    setUsed (id ("root"), sound.isOwn());
    if (kind == SoundDisplay::sample)
    {
        for (auto* name : { "loopStart", "loopEnd" }) setUsed (id (name), device.choice (id ("mode")) != 0);
        setUsed (id ("loopFade"), device.choice (id ("mode")) == 1);
    }
}

void SoundPage::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (size::controlHeight);
    place (id ("on"), top.removeFromLeft (34));
    top.removeFromLeft (size::gap);
    place (id ("sound"), top.removeFromLeft (150));
    soundMenu.setBounds (top.removeFromLeft (size::controlHeight + 4).withTrimmedLeft (4));
    place (id ("route"), top.removeFromRight (140));
    area.removeFromTop (6);

    // From the bottom up.
    const auto row = [&] (std::initializer_list<const char*> names)
    {
        std::vector<std::string> ids;
        for (auto* name : names) ids.push_back (id (name));
        shareRow (area.removeFromBottom (16), ids);
        area.removeFromBottom (2);
    };
    area.removeFromBottom (4);
    row ({ "keyTracking", "root" });

    if (kind == SoundDisplay::sample)
    {
        row ({ "loopStart", "loopEnd", "loopFade" });
        area.removeFromBottom (4);
        auto play = area.removeFromBottom (size::controlHeight);
        place (id ("mode"), play.removeFromLeft (200));
        play.removeFromLeft (size::gap);
        place (id ("reverse"), play.removeFromLeft (80));
        area.removeFromBottom (6);
        placeRow (area.removeFromBottom (ParameterKnob::cellHeight), { "start", "octave", "semitones", "fine", "level", "pan" });
    }
    else
    {
        row ({ "reverse", "width", "shape" });
        row ({ "octave", "semitones", "fine" });
        area.removeFromBottom (4);
        placeRow (area.removeFromBottom (ParameterKnob::cellHeight), { "position", "scan", "size", "density", "scatter", "pitchSpread", "level", "pan" });
    }

    area.removeFromBottom (6);
    sound.setBounds (area);
}

//==============================================================================
SubAndNoisePage::SubAndNoisePage (ShownDevice& d) : ControlGroup (d)
{
    addKnobs ({ { "sub.level", "Level" }, { "sub.octave", "Octave" }, { "noise.level", "Level" }, { "noise.keyTracking", "Key track" } });
    addChoice ("sub.wave", "Wave");
    addChoice ("sub.route", "To");
    addChoice ("noise.type", "Color");
    addChoice ("noise.route", "To");
}

void SubAndNoisePage::resized()
{
    clearHeadings();
    const auto row = [this] (juce::Rectangle<int> area, const char* heading, std::initializer_list<std::string_view> knobs, const char* choice, const char* route)
    {
        addHeading (heading, area.removeFromTop (headingHeight));
        placeKnobs (area.removeFromLeft (150).withHeight (ParameterKnob::cellHeight), knobs);
        area.removeFromLeft (12);
        for (auto* id : { choice, route })
        {
            dynamic_cast<ParameterChoice&> (control (id)).setLabelWidth (50);
            place (id, area.removeFromTop (size::controlHeight).withWidth (210));
            area.removeFromTop (6);
        }
    };
    row (getLocalBounds().withWidth (getWidth() / 2), "Sub", { "sub.level", "sub.octave" }, "sub.wave", "sub.route");
    row (getLocalBounds().withTrimmedLeft (getWidth() / 2), "Noise", { "noise.level", "noise.keyTracking" }, "noise.type", "noise.route");
}

//==============================================================================
SynthFilterPage::SynthFilterPage (ShownDevice& d, int number) : PrefixedPage (d, "filter" + std::to_string (number) + "."), curve (d, number)
{
    addAndMakeVisible (curve);
    addSwitch (id ("on"), "On");
    addChoice (id ("type"));
    for (auto [name, label] : { std::pair { "cutoff", "Cutoff" }, std::pair { "resonance", "Reso" }, std::pair { "drive", "Drive" }, std::pair { "morph", "Morph" },
                                std::pair { "keyTracking", "Key track" }, std::pair { "mix", "Mix" } }) addKnob (name, label);
}

void SynthFilterPage::refresh()
{
    ControlGroup::refresh();
    curve.refresh();
}

void SynthFilterPage::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (size::controlHeight);
    place (id ("on"), top.removeFromLeft (34));
    top.removeFromLeft (size::gap);
    place (id ("type"), top.withWidth (130));
    area.removeFromTop (6);
    placeRow (area.removeFromBottom (ParameterKnob::cellHeight), { "morph", "keyTracking", "mix" });
    area.removeFromBottom (2);
    placeRow (area.removeFromBottom (ParameterKnob::cellHeight), { "cutoff", "resonance", "drive" });
    area.removeFromBottom (4);
    curve.setBounds (area);
}

//==============================================================================
VoicePage::VoicePage (ShownDevice& d) : ControlGroup (d)
{
    addChoice ("mode", "Play");
    addChoice ("priority", "Priority");
    addChoice ("filter.routing", "Filters");
    addChoice ("glideMode", "Glide");
    addChoice ("glideScaling", "Time is");
    addSlider ("voices", "Voices");
    addKnobs ({ { "glideTime", "Glide" }, { "glideCurve", "Curve" }, { "velocity", "Velocity" } });
}

void VoicePage::refresh()
{
    ControlGroup::refresh();
    const bool isPoly = device.choice ("mode") == 0, glides = device.choice ("glideMode") != 0;
    setUsed ("voices", isPoly);
    setUsed ("priority", ! isPoly);
    for (auto* id : { "glideTime", "glideCurve", "glideScaling" }) setUsed (id, glides);
}

void VoicePage::resized()
{
    auto area = getLocalBounds();
    place ("voices", area.removeFromTop (ParameterSlider::height));
    area.removeFromTop (5);
    for (auto* id : { "mode", "priority", "filter.routing", "glideMode", "glideScaling" })
    {
        dynamic_cast<ParameterChoice&> (control (id)).setLabelWidth (56);
        place (id, area.removeFromTop (size::controlHeight));
        area.removeFromTop (3);
    }
    placeKnobs (area.removeFromTop (ParameterKnob::cellHeight), { "glideTime", "glideCurve", "velocity" });
}

//==============================================================================
SynthEnvelopePage::SynthEnvelopePage (ShownDevice& d, int number)
    : PrefixedPage (d, "env" + std::to_string (number) + "."),
      editor (d, { id ("delay"), id ("attack"), id ("hold"), id ("decay"), id ("sustain"), id ("release"), id ("attackCurve"), id ("decayCurve") })
{
    addAndMakeVisible (editor);
    for (auto [name, label] : { std::pair { "delay", "Delay" }, std::pair { "attack", "Attack" }, std::pair { "hold", "Hold" }, std::pair { "decay", "Decay" },
                                std::pair { "sustain", "Sustain" }, std::pair { "release", "Release" } }) addKnob (name, label);
    addSlider (id ("attackCurve"), "Attack curve");
    addSlider (id ("decayCurve"), "Decay curve");
}

void SynthEnvelopePage::refresh()
{
    ControlGroup::refresh();
    editor.refresh();
}

void SynthEnvelopePage::resized()
{
    auto area = getLocalBounds();
    shareRow (area.removeFromBottom (18), { id ("attackCurve"), id ("decayCurve") });
    area.removeFromBottom (size::relatedGap);
    placeRow (area.removeFromBottom (ParameterKnob::cellHeight), { "delay", "attack", "hold", "decay", "sustain", "release" });
    area.removeFromBottom (6);
    editor.setBounds (area);
}

//==============================================================================
SynthLfoPage::SynthLfoPage (ShownDevice& d, int number) : PrefixedPage (d, "lfo" + std::to_string (number) + "."), display (d, number), curve ("LFO " + juce::String (number))
{
    addAndMakeVisible (display);
    addChildComponent (curve);
    curve.setGrid (8);
    for (auto* name : { "shape", "mode", "sync", "length" }) addChoice (id (name));
    for (auto [name, label] : { std::pair { "rate", "Rate" }, std::pair { "phase", "Phase" }, std::pair { "delay", "Delay" }, std::pair { "rise", "Rise" },
                                std::pair { "smoothing", "Smooth" } }) addKnob (name, label);

    curve.onBegin = [this] { device.begin ("Draw LFO"); };
    curve.onChange = [this] (const dsp::PointCurve& c)
    {
        curveText = c.toString();
        device.changeProperties ({ { deviceRef (device.number), id ("curve"), curveText } });
    };
    curve.onEnd = [this] (bool shouldKeep) { device.end (shouldKeep); };
}

void SynthLfoPage::showCurve()
{
    // Escape ends the edit in the project, and the drag has to end with it.
    if (curve.isDragging() && ! device.isChanging()) curve.cancelDrag();

    auto* builtIn = device.builtIn();
    if (builtIn == nullptr || curve.isDragging()) return;

    const auto& texts = builtIn->processor()->data();
    const auto place = std::find_if (texts.begin(), texts.end(), [wanted = id ("curve")] (auto& t) { return t.id == wanted; });
    auto now = builtIn->dataText ((std::size_t) (place - texts.begin()));
    if (now.empty()) now = dsp::polysynth::defaultLfoCurve;
    curve.setColor (device.color());
    if (now == curveText) return;
    curveText = std::move (now);
    curve.setCurve (dsp::PointCurve::parse (curveText).curve);
}

void SynthLfoPage::refresh()
{
    ControlGroup::refresh();
    display.refresh();

    const bool isSynced = device.choice (id ("sync")) == 1;
    const bool isDrawn = (dsp::LfoShape) device.choice (id ("shape")) == dsp::LfoShape::curve;
    display.setVisible (! isDrawn);
    curve.setVisible (isDrawn);
    if (isDrawn) showCurve();
    setUsed (id ("rate"), ! isSynced);
    setUsed (id ("length"), isSynced);
}

void SynthLfoPage::resized()
{
    auto area = getLocalBounds();
    placeRow (area.removeFromBottom (ParameterKnob::cellHeight), { "rate", "phase", "delay", "rise", "smoothing" });
    area.removeFromBottom (6);
    auto choices = area.removeFromBottom (size::controlHeight);

    if (choices.getWidth() < 320)
    {
        // Words that are cut say nothing, so there are two rows.
        area.removeFromBottom (size::gap);
        shareRow (area.removeFromBottom (size::controlHeight), { id ("shape"), id ("mode") });
        shareRow (choices, { id ("sync"), id ("length") });
    }
    else
    {
        place (id ("shape"), choices.removeFromLeft ((choices.getWidth() - 40) / 4 + 40).withTrimmedRight (size::gap));
        shareRow (choices, { id ("mode"), id ("sync"), id ("length") });
    }

    area.removeFromBottom (6);
    display.setBounds (area);
    curve.setBounds (area);
}

//==============================================================================
MacroPage::MacroPage (ShownDevice& d) : ControlGroup (d)
{
    addKnobs ({ { "macro1", "Macro 1" }, { "macro2", "Macro 2" }, { "macro3", "Macro 3" }, { "macro4", "Macro 4" },
                { "macro5", "Macro 5" }, { "macro6", "Macro 6" }, { "macro7", "Macro 7" }, { "macro8", "Macro 8" } });
}

/** Under the names that the sound gives them. */
void MacroPage::refresh()
{
    ControlGroup::refresh();
    auto* builtIn = device.builtIn();
    if (builtIn == nullptr) return;
    const auto names = juce::StringArray::fromTokens (toJuce (builtIn->dataText (dsp::polysynth::text::macroNames)), ",", {});

    for (int i = 0; i < dsp::polysynth::numMacros; ++i)
    {
        const auto name = names[i].trim();
        knob ("macro" + std::to_string (i + 1)).setLabel (name.isNotEmpty() ? name : "Macro " + juce::String (i + 1));
    }
}

void MacroPage::resized()
{
    placeKnobs (getLocalBounds().withTrimmedTop (16).withHeight (ParameterKnob::cellHeight), { "macro1", "macro2", "macro3", "macro4" });
    placeKnobs (getLocalBounds().withTrimmedTop (96).withHeight (ParameterKnob::cellHeight), { "macro5", "macro6", "macro7", "macro8" });
}

//==============================================================================
ConnectionsPage::ConnectionsPage (ShownDevice& d, ModulationMap& m) : ControlGroup (d), map (m), list (d, m)
{
    addAndMakeVisible (list);
    for (int i = 0; i < dsp::polysynth::numModSlots; ++i) addSlider (ModulationMap::scaleId (i), std::to_string (i + 1).c_str());
}

void ConnectionsPage::refresh()
{
    ControlGroup::refresh();
    list.refresh();
    for (int i = 0; i < dsp::polysynth::numModSlots; ++i) setUsed (ModulationMap::scaleId (i), std::ranges::any_of (map.list(), [i] (auto& used) { return used.slot == i; }));
}

void ConnectionsPage::resized()
{
    clearHeadings();
    auto area = getLocalBounds();
    constexpr int perRow = 8, numRows = dsp::polysynth::numModSlots / perRow, rowHeight = 21;
    auto amounts = area.removeFromBottom (numRows * rowHeight + headingHeight + 4);
    area.removeFromBottom (8);
    addHeading ("Amount of each connection, by its number", amounts.removeFromTop (headingHeight));
    amounts.removeFromTop (4);
    for (int r = 0; r < numRows; ++r)
    {
        std::vector<std::string> ids;
        for (int i = 0; i < perRow; ++i) ids.push_back (ModulationMap::scaleId (r * perRow + i));
        shareRow (amounts.removeFromTop (rowHeight).withTrimmedBottom (3), ids);
    }

    addHeading ("Connections", area.removeFromTop (headingHeight));
    list.setBounds (area.withTrimmedTop (4));
}
}
