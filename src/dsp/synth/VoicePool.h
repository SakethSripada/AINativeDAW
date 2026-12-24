#pragma once

#include <array>
#include <cstdint>

namespace daw::dsp
{
/** A short fade to silence that ends a voice without a click. */
class FadeOut
{
public:
    void reset()                    { remaining = 0; length = 0; }
    bool isActive() const           { return length > 0; }
    bool isFinished() const         { return length > 0 && remaining == 0; }

    /** A fade that is already under way is never made longer. */
    void start (int samples)
    {
        samples = samples > 1 ? samples : 1;

        if (length != 0 && samples >= length)
            return;

        remaining = length == 0 ? samples : (int) ((std::int64_t) remaining * samples / length);
        length = samples;
    }

    void advance (int samples)      { remaining = remaining > samples ? remaining - samples : 0; }

    /** The gain a number of samples from now. Rounded at both ends, because even a corner is
        audible on a low sine. */
    float gainAfter (int samples) const
    {
        if (length == 0)
            return 1.0f;

        const float x = remaining > samples ? (float) (remaining - samples) / (float) length : 0.0f;
        return x * x * (3.0f - 2.0f * x);
    }

    float next()
    {
        advance (1);
        return gainAfter (0);
    }

private:
    int remaining = 0, length = 0;
};

/** A fixed set of voices. When the limit is reached, starting a note fades out the least
    audible voice: a released one if there is any, then the quietest, then the oldest.
    Faded voices finish in spare slots, so the new note never has to wait or cut.

    Voice needs isActive(), isFading(), isReleased(), level(), fadeOut (samples) and kill(). */
template <typename Voice, int maxPolyphony>
class VoicePool
{
public:
    static constexpr std::size_t capacity = (std::size_t) maxPolyphony * 2;

    /** Returns a silent voice for the caller to start. */
    Voice& claim (int polyphony, int fadeSamples)
    {
        limitTo (polyphony - 1, fadeSamples);
        auto* slot = findFree();

        // Reached only if every spare voice was stolen within one fade.
        if (slot == nullptr)
        {
            slot = findLeastAudible (true);
            slot->voice.kill();
        }

        slot->order = ++counter;
        return slot->voice;
    }

    /** Fades out the least audible voices until no more than that sound. */
    void limitTo (int most, int fadeSamples)
    {
        for (int sounding = countSounding(); sounding > most; --sounding)
            findLeastAudible (false)->voice.fadeOut (fadeSamples);
    }

    /** The voice started last that is still sounding, or null. */
    Voice* newest()
    {
        Slot* best = nullptr;

        for (auto& slot : slots)
            if (isSounding (slot.voice) && (best == nullptr || slot.order > best->order))
                best = &slot;

        return best != nullptr ? &best->voice : nullptr;
    }

    /** Every voice there is, sounding or not. For setting them up. */
    template <typename Function>
    void forEach (Function&& function)
    {
        for (auto& slot : slots)
            function (slot.voice);
    }

    template <typename Function>
    void forEachActive (Function&& function)
    {
        for (auto& slot : slots)
            if (slot.voice.isActive())
                function (slot.voice);
    }

    /** Leaves out voices that have been stolen or choked. */
    template <typename Function>
    void forEachSounding (Function&& function)
    {
        for (auto& slot : slots)
            if (isSounding (slot.voice))
                function (slot.voice);
    }

    void reset()
    {
        for (auto& slot : slots)
            slot.voice.kill();

        counter = 0;
    }

private:
    struct Slot
    {
        Voice voice;
        std::uint64_t order = 0;
    };

    static bool isSounding (const Voice& v)     { return v.isActive() && ! v.isFading(); }

    int countSounding() const
    {
        int count = 0;

        for (auto& slot : slots)
            count += isSounding (slot.voice) ? 1 : 0;

        return count;
    }

    Slot* findFree()
    {
        for (auto& slot : slots)
            if (! slot.voice.isActive())
                return &slot;

        return nullptr;
    }

    Slot* findLeastAudible (bool includeFading)
    {
        Slot* best = nullptr;

        const auto isBetter = [] (const Slot& a, const Slot& b)
        {
            if (a.voice.isReleased() != b.voice.isReleased())
                return a.voice.isReleased();

            if (a.voice.level() != b.voice.level())
                return a.voice.level() < b.voice.level();

            return a.order < b.order;
        };

        for (auto& slot : slots)
            if (includeFading ? slot.voice.isActive() : isSounding (slot.voice))
                if (best == nullptr || isBetter (slot, *best))
                    best = &slot;

        return best;
    }

    std::array<Slot, capacity> slots;
    std::uint64_t counter = 0;
};
}
