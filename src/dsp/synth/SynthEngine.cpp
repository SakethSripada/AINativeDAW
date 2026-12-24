#include "dsp/synth/SynthEngine.h"
#include "dsp/core/Denormals.h"
#include <bit>
#include <tuple>
#include <utility>

namespace daw::dsp::polysynth
{
namespace p = parameter;

namespace
{
constexpr double audibleHz = 20000, lowestCombHz = 27.5;
constexpr double changeFadeSeconds = 0.010, bendSeconds = 0.004, curveChangeSeconds = 0.005;

/** Divides what leaves the first filter between the second filter and the output. */
void splitFirstFilter (VoiceBuffers& buffers, float outputShare, float shareStep, int numSamples)
{
    auto& [first, second, output] = buffers.buses;

    for (int n = 0; n < numSamples; ++n)
    {
        const float share = outputShare + shareStep * (float) n;
        second.left[n] += first.left[n] * (1.0f - share);
        second.right[n] += first.right[n] * (1.0f - share);
        first.left[n] *= share;
        first.right[n] *= share;
    }
}
}

SynthEngine::SynthEngine (const ParameterTable& t) : patch (t), controls (t)
{
    context.patch = &patch;
}

void SynthEngine::prepare (const Setup& setup)
{
    context.sampleRate = setup.sampleRate;
    context.filterKernel = fastestFilterKernel();

    // Harmonics may pass the voices' Nyquist frequency as long as they fold back above hearing.
    // At high rates there is room for that without oversampling.
    const double topHz = std::min (audibleHz, 0.4535 * setup.sampleRate);
    context.oversampling = setup.sampleRate < 80000 ? 2 : 1;
    context.harmonicLimitHz = context.voiceRate() - topHz;

    halfband.prepare (topHz / (2.0 * setup.sampleRate), 100);
    latency = context.oversampling == 2 ? (int) std::lround (halfband.downDelay()) : 0;

    // Left uninitialized so that a synth without comb filters never touches this memory.
    // Each comb clears its own part when it starts.
    const auto combLength = std::bit_ceil ((std::size_t) (context.voiceRate() / lowestCombHz) + 8);
    constexpr auto spansPerVoice = std::tuple_size_v<Voice::CombMemory>;
    combMemory = std::make_unique_for_overwrite<float[]> (combLength * spansPerVoice * voices.capacity);

    voices.forEach ([this, next = combMemory.get(), combLength] (Voice& voice) mutable
    {
        if (! voice.hasSound())
            voice.setSound (createSound());

        Voice::CombMemory memory;

        for (auto& span : memory)
            span = { std::exchange (next, next + combLength), combLength };

        voice.setMemory (memory);
    });

    dcBlocker.prepare (setup.sampleRate);
    patch.prepare (setup.sampleRate, samplesPerTick);
    reset();
}

void SynthEngine::reset()
{
    voices.reset();
    halfband.reset();
    dcBlocker.reset();
    heldNotes.clear();
    soloVoice = nullptr;
    lastPitch = 60;
    random = Random (1);
    samplesToTick = 0;
    bendTarget = pressureTarget = wheelTarget = 0;
    context.bendSemitones = context.channelPressure = context.wheel = 0;
    freeCycles.fill (0.0);
    isOddNote = false;
    takeTexts();
    curveFades.fill (0);
    patch.settle();
    refreshContext (false);
    playingVoices = 0;
}

void SynthEngine::setParameter (std::size_t index, float value)
{
    patch.set (index, value);

    // What a connection makes of the release depends on the macros and on how far it is turned up.
    const auto isIn = [=] (int first, int count) { return index >= (std::size_t) first && index < (std::size_t) (first + count); };
    if (index == (std::size_t) p::of (0, p::release) || isIn (p::macros, numMacros) || isIn (p::amounts, numModSlots))
        updateTail();
}

void SynthEngine::updateTail()
{
    releaseSeconds.store (patch.highest (p::of (0, p::release), destination::of (0, destination::release)), std::memory_order_relaxed);
}

std::span<const MeterInfo> SynthEngine::meters() const
{
    static constexpr MeterInfo info[] { { "voices", "Playing voices", Unit::none } };
    return info;
}

std::array<bool, numBuses> SynthEngine::busesFor (Route route) const
{
    const bool isParallel = patch.choice<Routing> (p::filterRouting) == Routing::parallel;
    const bool usesFirst = patch.whole (p::of (0, p::filterOn)) == 1, usesSecond = patch.whole (p::of (1, p::filterOn)) == 1;

    switch (route)
    {
        // Side by side, a filter that is off would let the dry sound past the other one.
        case Route::both:       return { ! isParallel || usesFirst || ! usesSecond, isParallel && usesSecond, false };
        case Route::filter1:    return { true, false, false };
        case Route::filter2:    return { false, true, false };
        case Route::direct:     break;
    }

    return { false, false, true };
}

void SynthEngine::refreshFilterSlots (bool canFade)
{
    for (std::size_t slot = 0; slot < context.filters.size(); ++slot)
    {
        auto& s = context.filters[slot];
        const FilterChoice wanted { patch.whole (p::of ((int) slot, p::filterOn)) == 1, patch.choice<FilterType> (p::of ((int) slot, p::filterType)) };

        if (! canFade)
        {
            s.choices[s.current] = wanted;
            s.fadeRemaining = 0;
        }
        else if (s.fadeRemaining == 0 && wanted != s.choices[s.current])
        {
            s.current ^= 1;
            s.choices[s.current] = wanted;
            s.fadeRemaining = (int) (changeFadeSeconds * context.sampleRate);

            if (wanted.isOn)
                voices.forEachActive ([&] (Voice& voice) { voice.startFilter (slot, s.current, wanted.type); });
        }
    }
}

/** Brings what the voices see in line with the patch. Without sound there is nothing to fade. */
void SynthEngine::refreshContext (bool canFade)
{
    refreshFilterSlots (canFade);

    refreshSound();

    for (std::size_t i = 0; i < context.envelopes.size(); ++i)
        context.envelopes[i] = patch.envelope ((int) i);

    const float wantedShare = patch.choice<Routing> (p::filterRouting) == Routing::parallel ? 1.0f : 0.0f;

    if (canFade)
    {
        const float step = (float) (1.0 / (changeFadeSeconds * context.sampleRate));
        const float distance = wantedShare - parallelShare;
        parallelStep = std::abs (distance) <= step * samplesPerTick ? distance / samplesPerTick : std::copysign (step, distance);
    }
    else
    {
        parallelShare = wantedShare;
        parallelStep = 0;
    }
}

bool SynthEngine::isPlaying()
{
    bool found = false;
    voices.forEachActive ([&] (Voice&) { found = true; });
    return found;
}

void SynthEngine::jumpToTargets()
{
    context.bendSemitones = bendTarget;
    context.channelPressure = pressureTarget;
    context.wheel = wheelTarget;
}

void SynthEngine::sharedTick()
{
    samplesToTick = samplesPerTick;
    patch.tick();
    refreshContext (true);
    if (voiceLimit() < maxVoices) voices.limitTo (voiceLimit(), fadeSamples());

    const float follow = (float) onePoleCoefficient (bendSeconds, context.sampleRate / samplesPerTick);

    const auto approach = [=] (float& value, float goal)
    {
        value += (goal - value) * follow;
        if (std::abs (goal - value) < 1.0e-4f) value = goal;
    };

    approach (context.bendSemitones, bendTarget);
    approach (context.channelPressure, pressureTarget);
    approach (context.wheel, wheelTarget);
}

/** Works out the shared LFOs at a sample of the block. While the transport runs, synced ones
    follow the song position, so a render always hears the same movement in the same bar. */
void SynthEngine::updateFreeLfos (const Transport& transport, int position)
{
    const double beats = transport.beatPosition + position * transport.beatsPerMinute / 60.0 / context.sampleRate;

    for (std::size_t i = 0; i < context.lfos.size(); ++i)
    {
        auto& lfo = context.lfos[i];
        lfo = patch.lfo ((int) i, transport.beatsPerMinute);
        const auto* drawn = curves[i].latest().get();
        lfo.curve = drawn != nullptr ? &drawn->curve : nullptr;

        if (curveFades[i] > 0 && lfo.shape == LfoShape::curve)
            lfo.smoothing = std::max (lfo.smoothing, curveChangeSeconds * context.sampleRate);

        const bool isSynced = patch.whole (p::of ((int) i, p::sync)) == 1;

        if (isSynced && transport.isPlaying)
            freeCycles[i] = beats / LfoLength::beats (patch.whole (p::of ((int) i, p::length)));

        context.freeCycles[i] = freeCycles[i];
    }
}

void SynthEngine::process (Block& block)
{
    const ScopedNoDenormals noDenormals;

    takeTexts();

    if (! isPlaying())
    {
        patch.settle();
        refreshContext (false);
        jumpToTargets();
    }

    auto event = block.events.begin();

    for (int position = 0; position < block.numSamples;)
    {
        for (; event != block.events.end() && event->sampleOffset <= position; ++event)
            handle (*event);

        if (samplesToTick == 0)
            sharedTick();

        int length = std::min (block.numSamples - position, samplesToTick);

        if (event != block.events.end())
            length = std::min (length, event->sampleOffset - position);

        bool hasFreshLfos = false;
        int numPlaying = 0;

        voices.forEachActive ([&] (Voice& voice)
        {
            ++numPlaying;

            if (voice.isTickDue())
            {
                if (! hasFreshLfos)
                    updateFreeLfos (block.transport, position);

                hasFreshLfos = true;
                voice.tick (context, samplesToTick);
            }

            length = std::min (length, voice.samplesToTick());
        });

        if (numPlaying == 0)
            updateFreeLfos (block.transport, position);

        renderPiece (length);

        if (context.oversampling == 2)
        {
            // Writing over its own input is fine, as it reads ahead of what it writes.
            float* const audio[] { mixed.left, mixed.right };
            halfband.down (audio, audio, length);
        }

        dcBlocker.process (mixed.left, mixed.right, length);

        for (int i = 0; i < length; ++i)
        {
            block.left[position + i] += mixed.left[i];
            block.right[position + i] += mixed.right[i];
        }

        for (std::size_t i = 0; i < freeCycles.size(); ++i)
            freeCycles[i] += length * context.lfos[i].cyclesPerSample;

        for (auto& fade : curveFades)
            fade = std::max (0, fade - length);

        position += length;
        samplesToTick -= length;
        playingVoices.store ((float) numPlaying, std::memory_order_relaxed);
    }

    for (; event != block.events.end(); ++event)
        handle (*event);
}

void SynthEngine::renderPiece (int samples)
{
    mixed.clear();

    std::array<Voice*, FilterBatch::size> batch;
    std::size_t count = 0;

    voices.forEachActive ([&] (Voice& voice)
    {
        if (! voice.isAudible())
        {
            voice.finishPiece (samples);
            return;
        }

        batch[count++] = &voice;

        if (count == batch.size())
        {
            renderVoices (batch, samples);
            count = 0;
        }
    });

    if (count > 0)
        renderVoices (std::span (batch).first (count), samples);

    for (auto& slot : context.filters)
        slot.fadeRemaining = std::max (0, slot.fadeRemaining - samples);

    parallelShare += parallelStep * (float) samples;
}

void SynthEngine::renderVoices (std::span<Voice* const> batch, int samples)
{
    const int voiceSamples = samples * context.oversampling;

    for (std::size_t i = 0; i < batch.size(); ++i)
    {
        for (auto& bus : buffers[i].buses)
            bus.clear();

        batch[i]->render (context, buffers[i], samples);
    }

    runFilterSlot (0, batch, samples);

    // Without a second filter both routings come to the same.
    const auto& last = context.filters[1];
    const bool hasSecondFilter = last.choices[last.current].isOn || last.fadeRemaining > 0;

    if (hasSecondFilter)
    {
        const float step = parallelStep / (float) context.oversampling;

        for (std::size_t i = 0; i < batch.size(); ++i)
            splitFirstFilter (buffers[i], parallelShare, step, voiceSamples);

        runFilterSlot (1, batch, samples);
    }

    for (std::size_t i = 0; i < batch.size(); ++i)
    {
        auto& [first, second, output] = buffers[i].buses;

        for (int n = 0; n < voiceSamples; ++n)
        {
            output.left[n] += first.left[n] + second.left[n];
            output.right[n] += first.right[n] + second.right[n];
        }

        batch[i]->mix (context, output, mixed, samples);
        batch[i]->finishPiece (samples);
    }
}

/** Runs one filter of each voice on its bus. While its type changes, both types run. */
void SynthEngine::runFilterSlot (std::size_t slot, std::span<Voice* const> batch, int samples)
{
    const auto& s = context.filters[slot];
    std::array<StereoPiece*, FilterBatch::size> audio {}, fading {};
    std::array<StereoPiece, FilterBatch::size> copies;

    for (std::size_t i = 0; i < batch.size(); ++i)
    {
        audio[i] = &buffers[i].buses[slot];
        fading[i] = &copies[i];

        if (s.fadeRemaining > 0)
            copies[i] = *audio[i];
    }

    runFilter (slot, s.current, batch, audio, samples);

    if (s.fadeRemaining == 0)
        return;

    runFilter (slot, s.current ^ 1, batch, fading, samples);

    const float total = (float) (int) (changeFadeSeconds * context.sampleRate);
    const float start = (float) s.fadeRemaining / total;
    const float step = 1.0f / (total * (float) context.oversampling);

    for (std::size_t i = 0; i < batch.size(); ++i)
        for (int n = 0; n < samples * context.oversampling; ++n)
        {
            const float old = std::max (0.0f, start - step * (float) n);
            audio[i]->left[n] += (fading[i]->left[n] - audio[i]->left[n]) * old;
            audio[i]->right[n] += (fading[i]->right[n] - audio[i]->right[n]) * old;
        }
}

void SynthEngine::runFilter (std::size_t slot, std::size_t choice, std::span<Voice* const> batch, std::span<StereoPiece* const> audio, int samples)
{
    const auto& chosen = context.filters[slot].choices[choice];
    const int voiceSamples = samples * context.oversampling;

    if (! chosen.isOn)
        return;

    if (familyOf (chosen.type) == FilterFamily::comb)
    {
        for (std::size_t i = 0; i < batch.size(); ++i)
            batch[i]->filter (slot, choice).processComb (audio[i]->left, audio[i]->right, voiceSamples);

        return;
    }

    FilterBatch lanes;

    for (std::size_t i = 0; i < (std::size_t) FilterBatch::size; ++i)
    {
        const bool isUsed = i < batch.size();
        auto& lane = isUsed ? batch[i]->filter (slot, choice).lane() : spareLanes[i];
        auto& piece = isUsed ? *audio[i] : spareAudio[i];

        if (! isUsed)
        {
            // An idle lane still computes, so give it numbers that stay finite.
            lane = {};
            lane.value.v[FilterValues::drive] = 1;
            piece.clear();
        }

        lanes.lanes[i] = &lane;
        lanes.left[i] = piece.left;
        lanes.right[i] = piece.right;
        lanes.isMoving |= lane.isMoving;
        lanes.isDriven |= lane.value.v[FilterValues::drive] != 1.0f || lane.step.v[FilterValues::drive] != 0.0f;
    }

    context.filterKernel (familyOf (chosen.type), lanes, voiceSamples);
}
}
