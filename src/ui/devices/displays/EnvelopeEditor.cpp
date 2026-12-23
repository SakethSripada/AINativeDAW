#include "EnvelopeEditor.h"
#include "dsp/control/Envelope.h"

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

void EnvelopeEditor::draw (juce::Graphics& g)
{
    const auto s = shape();

    // Bends that can be set are the synth's, worked out as in Patch::envelope().
    const double attackBend = dsp::EnvelopeSettings::analogueAttack + (ids.attackCurve.empty() ? 0.0 : 0.065 * value (ids.attackCurve));
    const double fallBend = ids.decayCurve.empty() ? dsp::EnvelopeSettings::analogueFall : 5.0 + 0.05 * value (ids.decayCurve);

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

    bendTo (s.start, bottom(), s.attack, top(), attackBend);
    line.lineTo (s.hold, top());
    bendTo (s.hold, top(), s.decay, s.sustainY, fallBend);

    if (! ids.release.empty())
    {
        const float from = s.release - widthOf (ids.release);
        line.lineTo (from, s.sustainY);
        bendTo (from, s.sustainY, s.release, bottom(), fallBend);

        g.setColour (colour::line);
        g.fillRect (from, 0.0f, 1.0f, (float) getHeight());     // where the note ends
    }

    auto filled = line;
    filled.lineTo (line.getCurrentPosition().x, bottom());
    filled.closeSubPath();
    g.setColour (device.colour().withAlpha (0.22f));
    g.fillPath (filled);
    g.setColour (colour::on);
    g.strokePath (line, juce::PathStrokeType (1.5f));
}
}
