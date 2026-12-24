#include "dsp/devices/organ/OrganVoice.h"
#include "dsp/core/Simd.h"

namespace daw::dsp::organ
{
namespace
{
constexpr double contactSpread = 0.0045, bounceSeconds = 0.0004;
constexpr int never = 1 << 30;
}

void OrganVoice::strike (const Context& c, bool isRinging)
{
    Random random (press.seed);

    if (! isRinging)
    {
        contact.fill (0.0f);
        ownPhase.fill (0.0);
        wheels.fill (never);
    }

    loudness = 1.0f - c.dynamics * (1.0f - std::pow (press.velocity, 1.3f));
    kind = press.isAlone ? c.percussion : Percussion::off;
    knock = c.percussionLevel;

    // A fast finger closes the contacts closer together.
    const double spread = contactSpread * (1.3 - (double) press.velocity) * c.voiceRate, bounce = bounceSeconds * c.voiceRate;

    for (std::size_t i = 0; i < closesAt.size(); ++i)
    {
        closesAt[i] = (int) (spread * (double) random.unipolar());
        bouncesAt[i] = closesAt[i] + 1 + (int) (bounce * (0.5 + 2.0 * (double) random.unipolar()));
        opensAt[i] = never;
    }

    settled = (int) (spread + 4.0 * bounce) + 2;
    age = 0;
}

void OrganVoice::letGo (const Context& c, float velocity)
{
    Random random (press.seed + 1);
    const double spread = 0.6 * contactSpread * (1.3 - (double) velocity) * c.voiceRate;
    for (auto& at : opensAt) at = age + (int) (spread * (double) random.unipolar());
    settled = age + (int) spread + 2;
}

double OrganVoice::phaseAt (const Context& c, std::size_t i) const
{
    const bool isShared = wheels[i] >= 0 && wheels[i] < numWheels;
    return (isShared ? c.phase[(std::size_t) wheels[i]] : 0.0) + ownPhase[i];
}

void OrganVoice::tick (const Context& c)
{
    const double nearest = std::round (key() + (double) std::round (c.shift)), away = pitch + (double) c.shift - nearest;
    const double bent = std::exp2 (away / 12.0);

    for (std::size_t i = 0; i < wheels.size(); ++i)
    {
        const int plain = wheelOfKey ((int) nearest) + drawbarSteps[i], wheel = c.isFolded ? folded (plain) : plain;

        // A contact that gets another wheel while it sounds goes on from where the last one stood.
        if (wheel != wheels[i])
        {
            const double before = phaseAt (c, i);
            const bool isNew = std::exchange (wheels[i], wheel) == never;
            if (! isNew) ownPhase[i] += before - phaseAt (c, i);
        }

        const bool isShared = wheels[i] >= 0 && wheels[i] < numWheels;
        const double hz = isShared ? c.hz[(std::size_t) wheels[i]] : hzOfWheel (wheels[i]);
        ownHz[i] = isShared ? hz * (bent - 1.0) : hz * bent;
        const bool isAbove = hz * bent > 19500.0;
        if (std::exchange (isOutOfRange[i], isAbove) != isAbove) settled = std::max (settled, age + 1);
    }

    // From three milliseconds, which is silent, to a fiftieth of one. Contacts that open spark less.
    const double sharpness = (double) c.click * (isReleased() ? 0.4 : 1.0);
    slew = (float) (1.0 - std::exp (-1.0 / (0.003 * std::pow (0.006, sharpness) * c.voiceRate)));

    float loudest = 0;
    for (float x : contact) loudest = std::max (loudest, x);
    if (isReleased() && age > settled && loudest < 1.0e-4f) finish();
}

void OrganVoice::moveContacts()
{
    for (std::size_t i = 0; i < closesAt.size(); ++i)
    {
        const bool isBouncing = age >= bouncesAt[i] && age < bouncesAt[i] + (bouncesAt[i] - closesAt[i]) / 2;
        wanted[i] = ! isOutOfRange[i] && age >= closesAt[i] && ! isBouncing && age < opensAt[i] ? 1.0f : 0.0f;
    }
}

void OrganVoice::render (const Context& c, struck::Piece& out, int samples)
{
    alignas (32) Lanes phases {}, steps {}, gains {}, gainSteps {};

    for (std::size_t i = 0; i < wheels.size(); ++i)
    {
        const bool isShared = wheels[i] >= 0 && wheels[i] < numWheels;
        const auto w = (std::size_t) std::clamp (wheels[i], 0, numWheels - 1);
        const double start = phaseAt (c, i);
        phases[i] = (float) (start - std::floor (start));
        steps[i] = (float) (((isShared ? c.hz[w] : 0.0) + ownHz[i]) / c.voiceRate);
        gains[i] = c.drawbars[i] * loudness;
        gainSteps[i] = c.drawbarSteps[i] * loudness;
        ownPhase[i] += ownHz[i] * samples / c.voiceRate;
        ownPhase[i] -= std::floor (ownPhase[i]);
    }

    const auto struck = (std::size_t) (kind == Percussion::second ? 3 : 4);
    const Float8 share (slew), impurity (c.impurity);

    for (int n = 0; n < samples; ++n)
    {
        if (age <= settled) moveContacts();
        ++age;
        Float8 sum (0.0f);
        alignas (32) float tones[8];
        float knocked = 0;

        for (std::size_t at = 0; at < (std::size_t) numLanes; at += 8)
        {
            const Float8 i ((float) n);
            const Float8 tone = sinCycles (mulAdd (Float8::load (steps.data() + at), i, Float8::load (phases.data() + at)));
            const Float8 before = Float8::load (contact.data() + at), now = mulAdd (Float8::load (wanted.data() + at) - before, share, before);
            now.store (contact.data() + at);

            // A wheel isn't cut quite round, which gives it a little of its octave.
            const Float8 heard = (tone + impurity * (tone * tone - Float8 (0.5f))) * now;
            sum = mulAdd (heard, mulAdd (Float8::load (gainSteps.data() + at), i, Float8::load (gains.data() + at)), sum);
            if (at == 0 && kind != Percussion::off)
            {
                heard.store (tones);
                knocked = tones[struck] * knock * loudness;
                knock *= c.percussionFall;
            }
        }

        alignas (32) float parts[8];
        sum.store (parts);
        float y = parts[0] + parts[1] + parts[2] + parts[3] + parts[4] + parts[5] + parts[6] + parts[7] + knocked;
        if (isFading()) y *= fade.next();
        out.left[(std::size_t) n] += y;
        out.right[(std::size_t) n] += y;
    }

    if (fade.isFinished()) kill();
}
}
