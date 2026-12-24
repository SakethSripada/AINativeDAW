#include "EnvelopeEditor.h"
#include "dsp/control/Envelope.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
int EnvelopeEditor::numStages() const
{
    int count = 0;
    for (auto* id : { &ids.delay, &ids.attack, &ids.hold, &ids.decay, &ids.release }) count += id->empty() ? 0 : 1;
    return count;
}

float EnvelopeEditor::widthOf (const std::string& id) const
{
    return id.empty() ? 0.0f : ParameterAxis (device, id).fractionOf (value (id)) * stageWidth();
}

DeviceDisplay::Axis EnvelopeEditor::axisFor (const std::string& id, float from) const
{
    if (id.empty()) return {};
    return { id, [axis = ParameterAxis (device, id), from, width = stageWidth()] (float x) { return axis.valueAt ((x - from) / width); } };
}

EnvelopeEditor::Shape EnvelopeEditor::shape() const
{
    Shape s;
    s.start = 6.0f + widthOf (ids.delay);
    s.attack = s.start + widthOf (ids.attack);
    s.hold = s.attack + widthOf (ids.hold);
    s.decay = s.hold + widthOf (ids.decay);
    s.release = s.decay + (ids.sustain.empty() ? 0.0f : stageWidth() * 0.35f) + widthOf (ids.release);
    s.sustainY = ids.sustain.empty() ? bottom() : bottom() - ParameterAxis (device, ids.sustain).fractionOf (value (ids.sustain)) * (bottom() - top());
    return s;
}

std::vector<DeviceDisplay::Handle> EnvelopeEditor::handles() const
{
    const auto s = shape();
    std::vector<Handle> result;
    if (! ids.delay.empty()) result.push_back ({ "Delay", { s.start, bottom() }, axisFor (ids.delay, 6.0f), {} });
    result.push_back ({ "Attack", { s.attack, top() }, axisFor (ids.attack, s.start), {} });
    if (! ids.hold.empty()) result.push_back ({ "Hold", { s.hold, top() }, axisFor (ids.hold, s.attack), {} });

    Axis level;
    if (! ids.sustain.empty())
        level = { ids.sustain, [axis = ParameterAxis (device, ids.sustain), low = bottom(), height = bottom() - top()] (float y) { return axis.valueAt ((low - y) / height); } };
    result.push_back ({ ids.sustain.empty() ? "Decay" : "Decay and sustain", { s.decay, s.sustainY }, axisFor (ids.decay, s.hold), level });

    if (! ids.release.empty()) result.push_back ({ "Release", { s.release, bottom() }, axisFor (ids.release, s.release - widthOf (ids.release)), {} });
    return result;
}

// Bends that can be set are the synth's, worked out as in Patch::envelope().
double EnvelopeEditor::attackBend() const    { return dsp::EnvelopeSettings::analogAttack + (ids.attackCurve.empty() ? 0.0 : 0.065 * value (ids.attackCurve)); }
double EnvelopeEditor::fallBend() const      { return ids.decayCurve.empty() ? dsp::EnvelopeSettings::analogFall : 5.0 + 0.05 * value (ids.decayCurve); }

void EnvelopeEditor::refresh()
{
    DeviceDisplay::refresh();
    notes.update (device, secondsNow());

    std::vector<juce::Point<float>> now;
    for (auto& n : notes.all()) if (const auto place = placeOf (n)) now.push_back (*place);
    if (now == places) return;
    for (auto* list : { &places, &now }) for (auto& p : *list) repaint (juce::Rectangle<float> (18.0f, 18.0f).withCentre (p).getSmallestIntegerContainer());
    places = std::move (now);
}

/** Along the line, which gives every stage its own scale of time. */
std::optional<juce::Point<float>> EnvelopeEditor::placeOf (const SoundingNotes::Note& note) const
{
    const auto s = shape();
    const auto seconds = [this] (const std::string& id)
    {
        if (id.empty()) return 0.0;
        return (double) value (id) * (device.info (device.indexOf (id)).unit == dsp::Unit::milliseconds ? 0.001 : 1.0);
    };
    struct Stage { double seconds; float fromX, toX, fromY, toY; double bend; };
    const std::array<Stage, 4> stages { { { seconds (ids.delay), 6.0f, s.start, bottom(), bottom(), 0.0 }, { seconds (ids.attack), s.start, s.attack, bottom(), top(), attackBend() },
                                          { seconds (ids.hold), s.attack, s.hold, top(), top(), 0.0 }, { seconds (ids.decay), s.hold, s.decay, top(), s.sustainY, fallBend() } } };
    const auto between = [] (const Stage& stage, double f)
    {
        const double risen = stage.bend == 0.0 ? f : dsp::exponentialCurve (f, stage.bend);
        return juce::Point<float> (stage.fromX + (stage.toX - stage.fromX) * (float) f, stage.fromY + (stage.toY - stage.fromY) * (float) risen);
    };

    double held = note.age - note.sinceRelease;
    juce::Point<float> at { s.decay, s.sustainY };
    bool hasEnded = ids.sustain.empty();
    for (auto& stage : stages)
    {
        if (held < stage.seconds) { at = between (stage, held / stage.seconds); hasEnded = false; break; }
        held -= stage.seconds;
    }
    if (hasEnded) return {};
    if (note.isHeld || ids.release.empty()) return at;

    const double f = note.sinceRelease / juce::jmax (0.001, seconds (ids.release));
    if (f >= 1.0) return {};
    return between ({ 1.0, s.release - widthOf (ids.release), s.release, at.y, bottom(), fallBend() }, f);
}

void EnvelopeEditor::draw (juce::Graphics& g)
{
    for (auto& p : places)
    {
        drawDot (g, p, 13.0f, color::modulation.withAlpha (0.28f));
        drawDot (g, p, 6.0f, color::modulation);
    }
}

void EnvelopeEditor::drawShape (juce::Graphics& g)
{
    const auto s = shape();

    juce::Path line;
    line.startNewSubPath (6.0f, bottom());
    line.lineTo (s.start, bottom());

    const auto bendTo = [&] (float fromX, float fromY, float toX, float toY, double bend)
    {
        for (int i = 1; i <= 24; ++i)
        {
            const double f = i / 24.0;
            line.lineTo (fromX + (toX - fromX) * (float) f, fromY + (toY - fromY) * (float) dsp::exponentialCurve (f, bend));
        }
    };

    bendTo (s.start, bottom(), s.attack, top(), attackBend());
    line.lineTo (s.hold, top());
    bendTo (s.hold, top(), s.decay, s.sustainY, fallBend());

    if (! ids.release.empty())
    {
        const float from = s.release - widthOf (ids.release);
        line.lineTo (from, s.sustainY);
        bendTo (from, s.sustainY, s.release, bottom(), fallBend());

        g.setColour (color::line);
        g.fillRect (PixelGrid (g).down (from, hasTitle() ? (float) titleHeight : 0.0f, (float) getHeight()));      // where the note ends
    }

    drawLitCurve (g, line, device.color(), top(), bottom());
}
}
