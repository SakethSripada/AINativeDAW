#pragma once

#include "dsp/devices/organ/OrganParameters.h"
#include "dsp/devices/organ/Tonewheels.h"
#include "dsp/struck/KeyedVoices.h"

namespace daw::dsp::organ
{
/** What the keys share. The wheels turn all the time, so a key joins them wherever they are. */
struct Context
{
    double voiceRate = 96000;
    std::array<double, (std::size_t) numWheels> phase {};       // in turns, at the sample that comes next
    std::array<double, (std::size_t) numWheels> hz {};

    std::array<float, numDrawbars> drawbars {}, drawbarSteps {};    // gains, and how they move with each sample
    Percussion percussion = Percussion::off;
    float percussionLevel = 0, percussionFall = 0.999f;
    float click = 0.4f, dynamics = 0, shift = 0, impurity = 0;
    bool isFolded = true;
};

/** One key with nine contacts, each of which lets one wheel through. */
class OrganVoice final : public struck::KeyedVoice
{
public:
    bool canGoOn (const Context&) const         { return true; }
    void strike (const Context&, bool isRinging);
    void letGo (const Context&, float velocity);
    void tick (const Context&);
    void render (const Context&, struck::Piece&, int samples);
    float level() const override                { return isReleased() ? 0.1f * loudness : loudness; }

private:
    static constexpr int numLanes = 16;         // for nine contacts, in two groups of eight
    using Lanes = std::array<float, (std::size_t) numLanes>;

    void moveContacts();
    double phaseAt (const Context&, std::size_t contact) const;     // in turns, where its wheel stands

    std::array<int, numDrawbars> wheels {};
    std::array<double, numDrawbars> ownPhase {}, ownHz {};      // of wheels that this key has to itself, or is bent away from
    alignas (32) Lanes contact {}, wanted {};
    std::array<bool, numDrawbars> isOutOfRange {};              // so that its contact stays open
    std::array<int, numDrawbars> closesAt {}, bouncesAt {}, opensAt {};
    int age = 0, settled = 0;                   // in samples; when the last contact has stopped moving
    float loudness = 0, knock = 0, slew = 1;
    Percussion kind = Percussion::off;
};
}
