#include "dsp/control/Envelope.h"

namespace daw::dsp
{
void Envelope::start (const EnvelopeSettings& settings)     { enter (Stage::delay, settings); }

void Envelope::release (const EnvelopeSettings& settings)
{
    if (isActive() && currentStage != Stage::release)
        enter (Stage::release, settings);
}

double Envelope::lengthOf (Stage stage, const EnvelopeSettings& settings) const
{
    switch (stage)
    {
        case Stage::delay:      return std::floor (settings.delay);
        case Stage::attack:     return std::max (1.0, std::round (settings.attack));
        case Stage::hold:       return std::floor (settings.hold);
        case Stage::decay:      return std::max (1.0, std::round (settings.decay));
        case Stage::release:    return std::max (1.0, std::round (settings.release));
        case Stage::sustain:
        case Stage::idle:       break;
    }

    return 0;
}

void Envelope::enter (Stage stage, const EnvelopeSettings& settings)
{
    currentStage = stage;
    from = to = current;
    bend = 0;
    position = 0;
    length = lengthOf (stage, settings);

    if (stage == Stage::attack)         { to = 1; bend = settings.attackBend; }
    else if (stage == Stage::decay)     { to = settings.sustain; bend = settings.decayBend; }
    else if (stage == Stage::release)   { to = 0; bend = settings.decayBend; }
    else if (stage == Stage::idle)      { current = 0; }

    if (length == 0 && stage != Stage::sustain && stage != Stage::idle)
        enterNext (settings);
}

void Envelope::enterNext (const EnvelopeSettings& settings)
{
    current = to;

    switch (currentStage)
    {
        case Stage::delay:      return enter (Stage::attack, settings);
        case Stage::attack:     return enter (Stage::hold, settings);
        case Stage::hold:       return enter (Stage::decay, settings);
        case Stage::decay:      return enter (Stage::sustain, settings);
        case Stage::release:    return enter (Stage::idle, settings);
        case Stage::sustain:
        case Stage::idle:       break;
    }
}

/** When a stage's time changes while it runs, keeps the fraction already covered, which
    leaves the level where it is. */
void Envelope::followLength (const EnvelopeSettings& settings)
{
    const double wanted = lengthOf (currentStage, settings);

    if (wanted != length && length > 0)
    {
        position = std::min (std::floor (position * (std::max (1.0, wanted) / length)), std::max (1.0, wanted) - 1.0);
        length = std::max (1.0, wanted);
    }
}

void Envelope::advance (int samples, const EnvelopeSettings& settings)
{
    followLength (settings);

    while (samples > 0)
    {
        if (currentStage == Stage::idle)
            return;

        if (currentStage == Stage::sustain)
        {
            if (std::abs (current - settings.sustain) < 1.0e-7)
                current = settings.sustain;
            else
                current = settings.sustain + (current - settings.sustain) * std::pow (1.0 - settings.sustainFollow, samples);

            return;
        }

        const int step = (int) std::min ((double) samples, length - position);
        position += step;
        samples -= step;
        current = from + (to - from) * exponentialCurve (position / length, bend);

        if (position >= length)
            enterNext (settings);
    }
}

void Envelope::render (float* output, int samples, const EnvelopeSettings& settings)
{
    followLength (settings);

    for (int i = 0; i < samples;)
    {
        if (currentStage == Stage::idle)
        {
            std::fill (output + i, output + samples, 0.0f);
            return;
        }

        if (currentStage == Stage::sustain)
        {
            for (; i < samples; ++i)
            {
                output[i] = (float) current;
                current += (settings.sustain - current) * settings.sustainFollow;

                if (std::abs (settings.sustain - current) < 1.0e-7)
                {
                    current = settings.sustain;
                    std::fill (output + i, output + samples, (float) current);
                    return;
                }
            }

            return;
        }

        const int step = (int) std::min ((double) (samples - i), length - position);

        if (from == to)
        {
            std::fill_n (output + i, step, (float) current);
        }
        else
        {
            // The curve is a geometric series, so each sample follows from the last.
            const bool isStraight = std::abs (bend) < 1.0e-4;
            const double ratio = isStraight ? 1.0 : std::exp (-bend / length);
            const double offset = isStraight ? (to - from) / length
                                             : (from * -std::expm1 (-bend) + (to - from)) * std::expm1 (-bend / length) / std::expm1 (-bend);
            double y = current;

            for (int n = 0; n < step; ++n)
            {
                output[i + n] = (float) y;
                y = y * ratio + offset;
            }
        }

        i += step;
        position += step;
        current = from + (to - from) * exponentialCurve (position / length, bend);

        if (position >= length)
            enterNext (settings);
    }
}
}
