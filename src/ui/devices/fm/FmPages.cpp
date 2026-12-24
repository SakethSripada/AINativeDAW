#include "FmPages.h"
#include "AlgorithmDisplay.h"
#include "dsp/control/Envelope.h"
#include "dsp/core/Random.h"
#include "dsp/devices/fm/FmWaves.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace fm = dsp::fm;

//==============================================================================
DeviceDisplay::Axis OperatorEnvelope::timeAxis (const char* name, float from) const
{
    return { prefix + name, [axis = ParameterAxis (device, prefix + name), from, width = stageWidth()] (float x) { return axis.valueAt ((x - from) / width); } };
}

DeviceDisplay::Axis OperatorEnvelope::levelAxis (const char* name) const
{
    return { prefix + name, [axis = ParameterAxis (device, prefix + name), low = bottom(), height = bottom() - top()] (float y) { return axis.valueAt ((low - y) / height); } };
}

/** Each stage is as wide as its knob is far round, so a short attack can still be seen. */
OperatorEnvelope::Shape OperatorEnvelope::shape() const
{
    Shape s;
    s.start = 7.0f + widthOf ("delay") * 0.5f;
    s.attack = s.start + widthOf ("attack");
    s.hold = s.attack + widthOf ("hold") * 0.5f;
    s.decay = s.hold + widthOf ("decay");
    s.slope = s.decay + widthOf ("slope");
    s.held = s.slope + 20.0f;
    s.release = s.held + widthOf ("release");
    s.startY = heightOf ("start");
    s.breakY = heightOf ("break");
    s.sustainY = heightOf ("sustain");
    return s;
}

std::vector<DeviceDisplay::Handle> OperatorEnvelope::handles() const
{
    const auto s = shape();
    const auto half = [this] (const char* name, float from)
    {
        return Axis { prefix + name, [axis = ParameterAxis (device, prefix + name), from, width = stageWidth() * 0.5f] (float x) { return axis.valueAt ((x - from) / width); } };
    };

    return { { "Delay and start level", { s.start, s.startY }, half ("delay", 7.0f), levelAxis ("start") },
             { "Attack", { s.attack, top() }, timeAxis ("attack", s.start), {} },
             { "Hold", { s.hold, top() }, half ("hold", s.attack), {} },
             { "Decay and break", { s.decay, s.breakY }, timeAxis ("decay", s.hold), levelAxis ("break") },
             { "Slope and sustain", { s.slope, s.sustainY }, timeAxis ("slope", s.decay), levelAxis ("sustain") },
             { "Release", { s.release, bottom() }, timeAxis ("release", s.held), {} } };
}

void OperatorEnvelope::draw (juce::Graphics& g)
{
    const auto s = shape();

    // Worked out as in FmSound::updateEnvelope().
    const double attackBend = dsp::EnvelopeSettings::analogAttack + 0.065 * value (prefix + "attackCurve"), fallBend = 5.0 + 0.05 * value (prefix + "decayCurve");

    juce::Path line;
    line.startNewSubPath (7.0f, s.startY);
    line.lineTo (s.start, s.startY);

    const auto bendTo = [&] (juce::Point<float> from, juce::Point<float> to, double bend)
    {
        for (int i = 1; i <= 24; ++i)
        {
            const double f = i / 24.0;
            line.lineTo (from.x + (to.x - from.x) * (float) f, from.y + (to.y - from.y) * (float) dsp::exponentialCurve (f, bend));
        }
    };

    // Levels are drawn in decibels, where a fall that bends by 7 is close to straight.
    const double drawnFall = fallBend * 0.2;
    bendTo ({ s.start, s.startY }, { s.attack, top() }, attackBend);
    line.lineTo (s.hold, top());
    bendTo ({ s.hold, top() }, { s.decay, s.breakY }, drawnFall);
    bendTo ({ s.decay, s.breakY }, { s.slope, s.sustainY }, drawnFall);
    line.lineTo (s.held, s.sustainY);
    bendTo ({ s.held, s.sustainY }, { s.release, bottom() }, drawnFall);

    g.setColour (color::line);
    g.fillRect (PixelGrid (g).down (s.held, 0.0f, (float) getHeight()));        // where the note ends
    drawCurve (g, line, device.isOn (prefix + "on") ? tint : color::thumb, top(), bottom());

    if (device.isOn (prefix + "loop"))
    {
        g.setColour (color::text2);
        const float y = 4.0f;
        g.drawArrow ({ s.slope, y, s.start, y }, 1.0f, 5.0f, 6.0f);
    }
}

//==============================================================================
float KeyScaling::levelAt (float key) const
{
    const float octaves = (key - value (prefix + "keyCenter")) / 12.0f;
    return octaves < 0.0f ? -octaves * value (prefix + "keyBelow") : octaves * value (prefix + "keyAbove");
}

std::vector<DeviceDisplay::Handle> KeyScaling::handles() const
{
    const float center = value (prefix + "keyCenter"), width = (float) getWidth(), height = (float) getHeight();
    const auto slopeAt = [=] (float key)
    {
        const float octaves = std::abs (key - center) / 12.0f;
        return [=] (float y) { return juce::jlimit (-24.0, 24.0, (double) ((0.5f - y / height) * 110.0f / octaves)); };
    };

    std::vector<Handle> result { { "Key center", { xOf (center), yOf (0) }, { prefix + "keyCenter", [width] (float x) { return juce::jlimit (0.0, 127.0, (double) (x / width * 127.0f)); } }, {} } };
    if (center > 24) result.push_back ({ "Level below", { xOf (center - 24), yOf (levelAt (center - 24)) }, {}, { prefix + "keyBelow", slopeAt (center - 24) } });
    if (center < 103) result.push_back ({ "Level above", { xOf (center + 24), yOf (levelAt (center + 24)) }, {}, { prefix + "keyAbove", slopeAt (center + 24) } });
    return result;
}

void KeyScaling::draw (juce::Graphics& g)
{
    // The black keys along the bottom, so that it reads as a keyboard.
    const float keyboard = (float) getHeight() - 9.0f;
    g.setColour (color::recess);
    g.fillRect (0.0f, keyboard, (float) getWidth(), 9.0f);
    g.setColour (color::outline);
    for (int key = 0; key < 128; ++key)
        if (juce::MidiMessage::isMidiNoteBlack (key)) g.fillRect (xOf ((float) key) - 0.9f, keyboard, 1.8f, 5.0f);
    g.setColour (color::text3);
    for (int key = 24; key < 120; key += 24) drawText (g, "C" + juce::String (key / 12 - 1), TextStyle::small, juce::Rectangle<int> (30, 12).withPosition ((int) xOf ((float) key) - 1, (int) keyboard - 13));

    g.setColour (color::line);
    g.fillRect (PixelGrid (g).across (0.0f, yOf (0), (float) getWidth()));

    juce::Path line;
    for (int key = 0; key <= 127; ++key)
    {
        const juce::Point<float> p { xOf ((float) key), yOf (juce::jmin (24.0f, levelAt ((float) key))) };
        if (key == 0) line.startNewSubPath (p);
        else          line.lineTo (p);
    }
    drawCurve (g, line, device.isOn (prefix + "on") ? tint : color::thumb, 0.0f, (float) getHeight());
}

//==============================================================================
void OperatorWave::valuesChanged()
{
    const auto& table = fm::waves();
    constexpr int drawnLevel = 5;                   // still smooth when it is this small

    const auto idOf = [] (int i, const std::string& name) { return "op" + std::to_string (i + 1) + "." + name; };
    const auto waveOf = [&] (int i, double phase)
    {
        const int shape = device.choice (idOf (i, "wave"));
        return shape == fm::wave::noise ? dsp::Random::hash (7, (std::uint64_t) std::llround (phase * 48.0)) : table.read (drawnLevel, shape, phase);
    };

    // Those that modulate it are taken without what modulates them, which is enough to see what it does.
    const auto cyclesOf = [&] (int i)       // for each of middle C
    {
        return (double) (device.choice (idOf (i, "tuning")) == (int) fm::Tuning::fixed ? value (idOf (i, "hertz")) / 261.63f : value (idOf (i, "ratio")));
    };
    const auto gainOf = [&] (int i) { return value ("brightness") * 0.01f * juce::Decibels::decibelsToGain (value (idOf (i, "level"))); };
    const double own = juce::jmax (1.0e-3, cyclesOf (index));
    std::vector<std::tuple<int, double, double>> modulators;
    for (int by = 0; by < fm::numOperators; ++by)
        if (by != index && device.isOn (idOf (by, "on")))
            if (const float amount = value (idOf (index, "from" + std::to_string (by + 1))); amount > 0.0f)
                modulators.emplace_back (by, cyclesOf (by) / own,
                                         (double) (fm::shareOf (amount) * fm::modulationDepth * gainOf (by)));

    double before = 0;
    const double feedback = (double) (fm::shareOf (value (idOf (index, "feedback"))) * fm::feedbackDepth * gainOf (index));

    for (int i = -points; i < points; ++i)
    {
        const double phase = (double) i / points;
        double turned = phase + feedback * before;
        for (auto& [by, speed, depth] : modulators) turned += depth * (double) waveOf (by, phase * speed);
        before = (double) waveOf (index, turned);
        if (i >= 0) wave[(std::size_t) i] = (float) before;
    }
}

void OperatorWave::draw (juce::Graphics& g)
{
    const float middle = (float) getHeight() * 0.5f, reach = middle - 7.0f;
    g.setColour (color::line);
    g.fillRect (PixelGrid (g).across (0.0f, middle, (float) getWidth()));

    juce::Path path;
    for (int i = 0; i <= points; ++i)
    {
        const juce::Point<float> p { 4.0f + ((float) getWidth() - 8.0f) * (float) i / points, middle - reach * juce::jlimit (-1.15f, 1.15f, wave[(std::size_t) (i % points)]) };
        if (i == 0) path.startNewSubPath (p);
        else        path.lineTo (p);
    }
    g.setColour (device.isOn ("op" + std::to_string (index + 1) + ".on") ? tint : color::thumb);
    g.strokePath (path, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
OperatorPages::OperatorPages (ShownDevice& d, int i)
    : PrefixedPage (d, "op" + std::to_string (i + 1) + "."), index (i), tint (AlgorithmDisplay::colorOf (i)),
      wave (d, i, tint), shape (d, prefix, tint), scaling (d, prefix, tint)
{
    for (auto* c : std::initializer_list<juce::Component*> { &wave, &shape, &scaling }) addChildComponent (c);
    addSwitch (id ("on"), "On");
    addChoice (id ("wave"));
    addChoice (id ("route"), "To");

    addChoice (id ("tuning"));
    for (auto [name, label] : { std::pair { "ratio", "Ratio" }, std::pair { "hertz", "Frequency" }, std::pair { "detune", "Detune" }, std::pair { "offset", "Offset" },
                                std::pair { "level", "Level" }, std::pair { "output", "Output" }, std::pair { "pan", "Pan" } }) addKnob (name, label);
    addSlider (id ("phase"), "Phase");
    addSlider (id ("randomPhase"), "Random");
    own (tone, { "tuning", "ratio", "hertz", "detune", "offset", "level", "output", "pan", "phase", "randomPhase" });

    for (auto [name, label] : { std::pair { "attack", "Attack" }, std::pair { "hold", "Hold" }, std::pair { "decay", "Decay" }, std::pair { "break", "Break" },
                                std::pair { "slope", "Slope" }, std::pair { "sustain", "Sustain" }, std::pair { "release", "Release" } }) addKnob (name, label);
    addSlider (id ("delay"), "Delay");
    addSlider (id ("start"), "Start");
    addSlider (id ("attackCurve"), "Attack curve");
    addSlider (id ("decayCurve"), "Decay curve");
    addSwitch (id ("loop"), "Loop");
    own (envelope, { "delay", "start", "attack", "hold", "decay", "break", "slope", "sustain", "release", "attackCurve", "decayCurve", "loop" });

    for (auto [name, label] : { std::pair { "velocity", "Velocity" }, std::pair { "keyCenter", "Center" }, std::pair { "keyBelow", "Below" }, std::pair { "keyAbove", "Above" },
                                std::pair { "keyTimes", "Times" } }) addKnob (name, label);
    own (keys, { "velocity", "keyCenter", "keyBelow", "keyAbove", "keyTimes" });

    for (int by = 0; by < fm::numOperators; ++by)
    {
        const auto name = by == index ? std::string ("feedback") : "from" + std::to_string (by + 1);
        const auto label = by == index ? juce::String ("Feedback") : "From " + juce::String (by + 1);
        addKnob (name.c_str(), label.toRawUTF8());
        placed.emplace_back (inputs, id (name.c_str()));
    }

    show (tone);
}

void OperatorPages::own (Page p, std::initializer_list<const char*> names)
{
    for (auto* name : names) placed.emplace_back (p, id (name));
}

void OperatorPages::show (Page p)
{
    page = p;
    for (auto& [owner, name] : placed) control (name).setVisible (owner == page);
    wave.setVisible (page == tone);
    shape.setVisible (page == envelope);
    scaling.setVisible (page == keys);
    if (page == tone) refresh();
}

void OperatorPages::refresh()
{
    ControlGroup::refresh();
    for (auto* d : std::initializer_list<DeviceDisplay*> { &wave, &shape, &scaling }) if (d->isVisible()) d->refresh();

    const bool isFixed = device.choice (id ("tuning")) == 1;
    if (page == tone)
    {
        control (id ("ratio")).setVisible (! isFixed);
        control (id ("hertz")).setVisible (isFixed);
    }
    setUsed (id ("pan"), device.value (id ("output")) > 0.0f);
    setUsed (id ("route"), device.value (id ("output")) > 0.0f);

    if (page == inputs)
        for (int by = 0; by < fm::numOperators; ++by)
            if (by != index) setUsed (id ("from") + std::to_string (by + 1), device.isOn ("op" + std::to_string (by + 1) + ".on"));
}

void OperatorPages::paint (juce::Graphics& g)
{
    ControlGroup::paint (g);
    drawDot (g, { 8.0f, (float) size::controlHeight * 0.5f }, 9.0f, tint);
    g.setColour (color::text);
    drawText (g, "Operator " + juce::String (index + 1), TextStyle::strong, { 18, 0, 80, size::controlHeight });
}

void OperatorPages::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (size::controlHeight).withTrimmedLeft (100);
    place (id ("on"), top.removeFromLeft (34));
    top.removeFromLeft (size::gap);
    place (id ("wave"), top.removeFromLeft (124));
    place (id ("route"), top.removeFromRight (140));
    area.removeFromTop (8);

    {
        auto rest = area;
        auto upper = rest.removeFromTop (92);
        wave.setBounds (upper.removeFromLeft (150));
        upper.removeFromLeft (10);
        placeRow (upper.removeFromTop (ParameterKnob::cellHeight), { "ratio", "detune", "offset" });
        control (id ("hertz")).setBounds (control (id ("ratio")).getBounds());
        upper.removeFromTop (4);
        place (id ("tuning"), upper.removeFromTop (size::controlHeight).withWidth (90));
        rest.removeFromTop (12);
        auto lower = rest.removeFromTop (ParameterKnob::cellHeight);
        placeRow (lower.removeFromLeft (210), { "level", "output", "pan" });
        lower.removeFromLeft (14);
        lower.removeFromTop (6);
        place (id ("phase"), lower.removeFromTop (ParameterSlider::height));
        lower.removeFromTop (6);
        place (id ("randomPhase"), lower.removeFromTop (ParameterSlider::height));
    }
    {
        auto rest = area;
        shape.setBounds (rest.removeFromTop (82));
        rest.removeFromTop (5);
        placeRow (rest.removeFromTop (ParameterKnob::cellHeight), { "attack", "hold", "decay", "break", "slope", "sustain", "release" });
        rest.removeFromTop (5);
        auto row = rest.removeFromTop (18);
        place (id ("loop"), row.removeFromRight (44).withHeight (39));
        row.removeFromRight (size::gap);
        shareRow (row, { id ("delay"), id ("start") });
        rest.removeFromTop (3);
        shareRow (rest.removeFromTop (18).withTrimmedRight (44 + size::gap), { id ("attackCurve"), id ("decayCurve") });
    }
    {
        auto rest = area;
        scaling.setBounds (rest.removeFromTop (110));
        rest.removeFromTop (10);
        placeRow (rest.removeFromTop (ParameterKnob::cellHeight), { "velocity", "keyCenter", "keyBelow", "keyAbove", "keyTimes" });
    }

    for (int by = 0; by < fm::numOperators; ++by)
    {
        const int each = area.getWidth() / 4;
        const auto name = by == index ? id ("feedback") : id ("from") + std::to_string (by + 1);
        place (name, juce::Rectangle<int> (area.getX() + by % 4 * each, area.getY() + 14 + by / 4 * (ParameterKnob::cellHeight + 14), each, ParameterKnob::cellHeight)
                         .withSizeKeepingCentre (72, ParameterKnob::cellHeight));
    }
}

//==============================================================================
CommonPage::CommonPage (ShownDevice& d) : ControlGroup (d)
{
    addKnobs ({ { "brightness", "Brightness" }, { "times", "Times" }, { "unison", "Unison" }, { "unisonDetune", "Detune" }, { "unisonBlend", "Blend" }, { "unisonSpread", "Spread" } });
}

void CommonPage::refresh()
{
    ControlGroup::refresh();
    const bool isThick = device.value ("unison") > 1.5f;
    for (auto* id : { "unisonDetune", "unisonBlend", "unisonSpread" }) setUsed (id, isThick);
}

void CommonPage::resized()
{
    placeKnobs (getLocalBounds(), { "brightness", "times", "unison", "unisonDetune", "unisonBlend", "unisonSpread" });
}
}
