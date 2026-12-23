#include "dsp/devices/wavetable/Synth.h"
#include "dsp/core/Denormals.h"
#include "dsp/synth/FactoryTables.h"
#include <bit>
#include <tuple>

namespace daw::dsp
{
std::unique_ptr<Processor> WavetableDevice::create()    { return std::make_unique<wavetable::Synth>(); }
}

namespace daw::dsp::wavetable
{
namespace p = parameter;

namespace
{
constexpr double audibleHz = 20000, lowestCombHz = 27.5;
constexpr double changeFadeSeconds = 0.010, bendSeconds = 0.004;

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

void Synth::prepare (const Setup& setup)
{
    const auto& tables = FactoryTables::shared();
    context.patch = &patch;
    context.sampleRate = setup.sampleRate;
    context.oscillatorKernel = fastestOscillatorKernel();
    context.filterKernel = fastestFilterKernel();

    // Harmonics may pass the voices' Nyquist frequency as long as they fold back above hearing.
    // At high rates there is room for that without oversampling.
    const double topHz = std::min (audibleHz, 0.4535 * setup.sampleRate);
    context.oversampling = setup.sampleRate < 80000 ? 2 : 1;
    context.harmonicLimitHz = context.voiceRate() - topHz;

    halfband.prepare (topHz / (2.0 * setup.sampleRate), 100);
    latency = context.oversampling == 2 ? (int) std::lround (halfband.downDelay()) : 0;

    // Left uninitialised so that a synth without comb filters never touches this memory.
    // Each comb clears its own part when it starts.
    const auto combLength = std::bit_ceil ((std::size_t) (context.voiceRate() / lowestCombHz) + 8);
    constexpr auto spansPerVoice = std::tuple_size_v<Voice::CombMemory>;
    combMemory = std::make_unique_for_overwrite<float[]> (combLength * spansPerVoice * voices.capacity);

    voices.forEach ([next = combMemory.get(), combLength] (Voice& voice) mutable
    {
        Voice::CombMemory memory;

        for (auto& span : memory)
            span = { std::exchange (next, next + combLength), combLength };

        voice.setMemory (memory);
    });

    context.sources[subOscillator].oscillator.table = &tables.table (0);
    context.sources[noise].oscillator = { &tables.noise (0), Warp::off, 2 };
    patch.prepare (setup.sampleRate, samplesPerTick);
    reset();
}

void Synth::reset()
{
    voices.reset();
    halfband.reset();
    heldNotes.clear();
    soloVoice = nullptr;
    lastPitch = 60;
    random = Random (1);
    samplesToTick = 0;
    bendTarget = pressureTarget = wheelTarget = 0;
    context.bendSemitones = context.channelPressure = context.wheel = 0;
    freeCycles.fill (0.0);
    patch.settle();
    refreshContext (false);
    playingVoices = 0;
}

void Synth::setParameter (std::size_t index, float value)
{
    patch.set (index, value);

    if (index == (std::size_t) p::of (0, p::release))
        releaseSeconds.store (value, std::memory_order_relaxed);
}

std::span<const MeterInfo> Synth::meters() const
{
    static constexpr MeterInfo info[] { { "voices", "Playing voices", Unit::none } };
    return info;
}

void Synth::setUserTable (int oscillator, std::shared_ptr<const Wavetable> table)
{
    userTables.at ((std::size_t) oscillator).publish (std::move (table));
}

SourceConfig Synth::sourceConfig (std::size_t index) const
{
    const auto& tables = FactoryTables::shared();
    SourceConfig config;
    auto route = Route::both;

    if (index < (std::size_t) numOscillators)
    {
        const int i = (int) index;
        const auto* user = context.userTables[index].get();
        config.oscillator = { user != nullptr ? user : &tables.table (patch.whole (p::of (i, p::table))),
                              patch.choice<Warp> (p::of (i, p::warpMode)), patch.whole (p::of (i, p::unison)) };
        config.isOn = patch.whole (p::of (i, p::isOn)) == 1;
        config.modMode = patch.choice<ModMode> (p::of (i, p::modMode));
        route = patch.choice<Route> (p::of (i, p::route));

        switch (patch.choice<ModInput> (p::of (i, p::modSource)))
        {
            case ModInput::otherOscillator:     config.modulator = i == 0 ? oscillator2 : oscillator1; break;
            case ModInput::sub:                 config.modulator = subOscillator; break;
            case ModInput::noise:               config.modulator = noise; break;
        }
    }
    else
    {
        const bool isNoise = index == noise;
        const int levelDestination = isNoise ? destination::noiseLevel : destination::subLevel;
        const auto slots = patch.slots();

        config.oscillator = isNoise ? UnisonOscillator::Config { &tables.noise (patch.whole (p::noiseType)), Warp::off, 2 }
                                    : UnisonOscillator::Config { &tables.table (0), Warp::off, 1 };
        config.isOn = patch.value (isNoise ? p::noiseLevel : p::subLevel) > silentDb
                       || std::any_of (slots.begin(), slots.end(), [=] (const auto& slot) { return slot.destination == levelDestination; });
        route = patch.choice<Route> (isNoise ? p::noiseRoute : p::subRoute);
    }

    const bool isParallel = patch.choice<Routing> (p::filterRouting) == Routing::parallel;
    const bool usesFirst = patch.whole (p::of (0, p::filterOn)) == 1, usesSecond = patch.whole (p::of (1, p::filterOn)) == 1;

    switch (route)
    {
        // Side by side, a filter that is off would let the dry sound past the other one.
        case Route::both:       config.toBus = { ! isParallel || usesFirst || ! usesSecond, isParallel && usesSecond, false }; break;
        case Route::filter1:    config.toBus = { true, false, false }; break;
        case Route::filter2:    config.toBus = { false, true, false }; break;
        case Route::direct:     config.toBus = { false, false, true }; break;
    }

    return config;
}

void Synth::refreshFilterSlots (bool canFade)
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
void Synth::refreshContext (bool canFade)
{
    refreshFilterSlots (canFade);

    for (std::size_t i = 0; i < userTables.size(); ++i)
        if (userTables[i].update())
            context.userTables[i] = userTables[i].latest();

    for (std::size_t i = 0; i < context.sources.size(); ++i)
        context.sources[i] = sourceConfig (i);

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

void Synth::sharedTick()
{
    samplesToTick = samplesPerTick;
    patch.tick();
    refreshContext (true);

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
void Synth::updateFreeLfos (const Transport& transport, int position)
{
    const double beats = transport.beatPosition + position * transport.beatsPerMinute / 60.0 / context.sampleRate;

    for (std::size_t i = 0; i < context.lfos.size(); ++i)
    {
        context.lfos[i] = patch.lfo ((int) i, transport.beatsPerMinute);
        const bool isSynced = patch.whole (p::of ((int) i, p::sync)) == 1;

        if (isSynced && transport.isPlaying)
            freeCycles[i] = beats / LfoLength::beats (patch.whole (p::of ((int) i, p::length)));

        context.freeCycles[i] = freeCycles[i];
    }
}

void Synth::process (Block& block)
{
    const ScopedNoDenormals noDenormals;

    bool isSilent = true;
    voices.forEachActive ([&] (Voice&) { isSilent = false; });

    if (isSilent)
    {
        patch.settle();
        refreshContext (false);
        context.bendSemitones = bendTarget;
        context.channelPressure = pressureTarget;
        context.wheel = wheelTarget;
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

        for (int i = 0; i < length; ++i)
        {
            block.left[position + i] += mixed.left[i];
            block.right[position + i] += mixed.right[i];
        }

        for (std::size_t i = 0; i < freeCycles.size(); ++i)
            freeCycles[i] += length * context.lfos[i].cyclesPerSample;

        position += length;
        samplesToTick -= length;
        playingVoices.store ((float) numPlaying, std::memory_order_relaxed);
    }

    for (; event != block.events.end(); ++event)
        handle (*event);
}

void Synth::renderPiece (int samples)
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

void Synth::renderVoices (std::span<Voice* const> batch, int samples)
{
    const int voiceSamples = samples * context.oversampling;

    for (std::size_t i = 0; i < batch.size(); ++i)
    {
        for (auto& bus : buffers[i].buses)
            bus.clear();

        batch[i]->renderSources (context, buffers[i], samples);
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
void Synth::runFilterSlot (std::size_t slot, std::span<Voice* const> batch, int samples)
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

void Synth::runFilter (std::size_t slot, std::size_t choice, std::span<Voice* const> batch, std::span<StereoPiece* const> audio, int samples)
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
