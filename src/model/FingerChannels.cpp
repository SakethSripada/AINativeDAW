#include "FingerChannels.h"

namespace daw
{
namespace
{
constexpr double slideStep = 1.0 / 64.0;                // beats between two moves of a wheel

int wheelAt (double semitones)
{
    return juce::jlimit (0, 16383, juce::roundToInt (8192.0 + 8192.0 * semitones / FingerChannels::bendRange));
}

struct Finger
{
    int pitch = 0;
    double end = -1.0;
    double bend = 0;                                    // semitones
};
}

void FingerChannels::addTo (juce::MidiMessageSequence& sequence, const std::vector<Played>& notes)
{
    if (notes.empty()) return;

    // Says that the channels belong to fingers, and how far their wheels reach.
    for (const auto entry : juce::MPEMessages::setLowerZone (lastChannel - firstChannel + 1, bendRange)) sequence.addEvent (entry.getMessage(), 0.0);

    std::array<Finger, lastChannel + 1> fingers;

    for (auto& played : notes)
    {
        const auto& n = played.note;

        if (n.slide)
        {
            // It takes along whatever sounds when it begins.
            const double length = juce::jmax (slideStep, (double) n.length / notation::ticksPerBeat);
            for (int channel = firstChannel; channel <= lastChannel; ++channel)
            {
                auto& finger = fingers[(std::size_t) channel];
                if (finger.end <= played.start) continue;
                const double from = finger.bend, to = juce::jlimit (-(double) bendRange, (double) bendRange, (double) (n.pitch - finger.pitch));

                for (double at = slideStep; ; at += slideStep)
                {
                    const double part = juce::jmin (1.0, at / length);
                    sequence.addEvent (juce::MidiMessage::pitchWheel (channel, wheelAt (from + (to - from) * part)), played.start + part * length);
                    if (part >= 1.0) break;
                }

                finger.bend = to;
            }

            continue;
        }

        // The one that has been free for longest, or else the one that will be free first.
        int channel = firstChannel;
        for (int i = firstChannel; i <= lastChannel; ++i) if (fingers[(std::size_t) i].end < fingers[(std::size_t) channel].end) channel = i;

        fingers[(std::size_t) channel] = { n.pitch, played.end, n.fine / 100.0 };
        sequence.addEvent (juce::MidiMessage::pitchWheel (channel, wheelAt (n.fine / 100.0)), played.start);
        sequence.addEvent (juce::MidiMessage::controllerEvent (channel, 10, juce::jlimit (0, 127, 64 + juce::roundToInt (n.pan * 0.63))), played.start);
        sequence.addEvent (juce::MidiMessage::noteOn (channel, n.pitch, (juce::uint8) played.velocity), played.start);
        sequence.addEvent (juce::MidiMessage::noteOff (channel, n.pitch, (juce::uint8) n.release), played.end);
    }
}
}
