#include "Knobs.h"
#include "commands/Properties.h"

namespace daw::recording
{
Knobs::Knobs (commands::Session& s, std::function<Ref()> track) : session (s), currentTrack (std::move (track))
{
    session.project().edit().engine.getDeviceManager().addChangeListener (this);
    listen();
}

Knobs::~Knobs()
{
    finishTurn();
    session.project().edit().engine.getDeviceManager().removeChangeListener (this);
    for (auto& device : session.project().edit().engine.getDeviceManager().getMidiInDevices())
        if (auto* physical = dynamic_cast<te::PhysicalMidiInputDevice*> (device.get())) physical->removeListener (this);
}

void Knobs::listen()
{
    for (auto& device : session.project().edit().engine.getDeviceManager().getMidiInDevices())
        if (auto* physical = dynamic_cast<te::PhysicalMidiInputDevice*> (device.get()))
        {
            physical->removeListener (this);
            physical->addListener (this);
        }
}

void Knobs::learn (const commands::PropertyRef& value, bool isEverywhere)
{
    wanted = value;
    wantsEverywhere = isEverywhere;
    if (onChange) onChange();
}

void Knobs::stopLearning()
{
    if (! wanted) return;
    wanted.reset();
    if (onChange) onChange();
}

//==============================================================================
void Knobs::handleIncomingMidiMessage (const juce::MidiMessage& m)
{
    if (m.isController()) moved (m.getControllerNumber(), m.getChannel(), m.getControllerValue());
}

void Knobs::moved (int cc, int channel, int position)
{
    {
        const std::scoped_lock hold (mutex);
        const auto known = std::ranges::find_if (moves, [&] (auto& m) { return m.cc == cc && m.channel == channel; });
        if (known != moves.end()) known->position = position; else moves.push_back ({ cc, channel, position });
    }

    triggerAsyncUpdate();
}

void Knobs::handleAsyncUpdate()
{
    std::vector<Move> latest;

    {
        const std::scoped_lock hold (mutex);
        latest.swap (moves);
    }

    for (auto& move : latest)
    {
        if (wanted) { connect (move); continue; }

        for (auto& link : controls::linksOf (session.project()))
            if (link.knob.hears (move.cc, move.channel)) turn ({ link.target, link.property }, move.position);

        for (auto& link : controls::generalLinks (session.project().edit().engine))
            if (link.knob.hears (move.cc, move.channel))
                if (const auto value = commands::findGeneral (session.project(), link.what, currentTrack())) turn (*value, move.position);
    }
}

/** The knob holds the value from the start, as it was turned to choose it. */
void Knobs::connect (const Move& move)
{
    const auto value = *std::exchange (wanted, std::nullopt);
    const auto done = session.perform<commands::KnobConnect> ({ value, move.cc, move.channel, wantsEverywhere }, "user", "Connect a knob");
    if (onChange) onChange();
    if (! done) { if (onProblem) onProblem (done.error()); return; }

    std::erase_if (held, [&] (auto& h) { return h.target == value.ref && h.property == value.name; });
    held.push_back ({ value.ref, value.name, move.position, true });
    if (onConnected) onConnected ("Knob " + juce::String (move.cc) + " moves " + juce::String (value.ref.toString() + "." + value.name) + " now");
}

bool Knobs::takesHold (const commands::PropertyRef& value, int position, float now)
{
    auto known = std::ranges::find_if (held, [&] (auto& h) { return h.target == value.ref && h.property == value.name; });
    if (known == held.end()) known = held.insert (held.end(), Held { value.ref, value.name });

    // Something else may have moved the value since.
    const int at = juce::roundToInt (now * 127.0f), last = std::exchange (known->lastPosition, position);
    constexpr int close = 3;
    const bool wasMoved = std::abs (now - known->left) > 0.0001f;       // a choice stands beside the knob without that
    if (known->isHeld && last >= 0 && wasMoved && std::abs (last - at) > close) known->isHeld = false;
    if (! known->isHeld) known->isHeld = std::abs (position - at) <= close || (last >= 0 && std::min (last, position) <= at && at <= std::max (last, position));
    return known->isHeld;
}

void Knobs::turn (const commands::PropertyRef& value, int position)
{
    const auto property = commands::findProperty (session.project(), value.ref, value.name);
    if (! property) return;
    const auto* parameter = commands::parameterOf (session.project(), value.ref, *property);
    if (parameter == nullptr || ! property->automation) return;

    const auto& range = parameter->valueRange;
    if (! takesHold ({ value.ref, property->name }, position, range.convertTo0to1 (parameter->getCurrentExplicitValue()))) return;

    // Where someone drags something else, the hand on the mouse goes first.
    if (! isTurning && ! session.beginGesture ("Turn a knob")) return;
    isTurning = true;
    const auto text = property->automation->print (*parameter, range.convertFrom0to1 ((float) position / 127.0f));
    const auto known = std::ranges::find_if (turned, [&] (auto& v) { return v.object == value.ref && v.property == property->name; });
    if (known != turned.end()) known->value = text; else turned.push_back ({ value.ref, property->name, text });
    if (const auto done = session.updateGesture (turned); ! done && onProblem) onProblem (done.error());

    // What was written may have been rounded, or moved the value to the nearest choice.
    if (const auto* now = commands::parameterOf (session.project(), value.ref, *property))
        std::ranges::find_if (held, [&] (auto& h) { return h.target == value.ref && h.property == property->name; })->left = range.convertTo0to1 (now->getCurrentExplicitValue());
    startTimer (restMilliseconds);
}

void Knobs::finishTurn()
{
    stopTimer();
    turned.clear();
    if (std::exchange (isTurning, false)) session.commitGesture();
}
}
