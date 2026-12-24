#pragma once

#include "dsp/grain/GrainSource.h"

namespace daw::dsp
{
/** How a grain swells and dies away: two smooth ramps with a steady part between them. Grains
    of one shape add up to a steady level when each begins as the ramp down of the last does. */
struct GrainWindow
{
    float attack = 0.5f, release = 0.5f;                // shares of the length, together at most 1

    /** 0 is a smooth bell and 1 nearly square. The skew moves the peak: -1 strikes and fades,
        1 swells and stops. */
    static GrainWindow make (float shape, float skew)
    {
        const float ramps = 1.0f - 0.95f * std::clamp (shape, 0.0f, 1.0f);
        const float attack = std::clamp (0.5f + 0.5f * skew, 0.02f, 0.98f) * ramps;
        return { attack, ramps - attack };
    }

    float mean() const                                  { return 1.0f - 0.5f * (attack + release); }
    float meanSquare() const                            { return 1.0f - (22.0f / 35.0f) * (attack + release); }

    /** The rise from 0 to 1, whose mirror image completes it to 1. */
    static float ramp (float x)                         { return x * x * (3.0f - 2.0f * x); }
};

struct Grain
{
    double position = 0, speed = 1;                     // in the source; a negative speed plays backwards
    int length = 0;                                     // in samples
    int delay = 0;                                      // before it starts, counted from the next block
    float left = 1, right = 1;                          // gains
    GrainWindow window;
};

/** Plays any number of grains, up to a limit, from one source. */
template <typename Source>
class Grains
{
public:
    /** Allocates. */
    void prepare (int maxGrains)                        { active.clear(); active.reserve ((std::size_t) maxGrains); }
    void reset()                                        { active.clear(); }
    int numActive() const                               { return (int) active.size(); }

    /** Adds a grain unless the limit is reached. */
    void add (const Grain& grain)
    {
        if (active.size() < active.capacity() && grain.length > 0)
            active.push_back ({ grain, 0, 1.0f / std::max (1.0f, grain.window.attack * (float) grain.length),
                                1.0f / std::max (1.0f, grain.window.release * (float) grain.length) });
    }

    /** Adds the grains to the outputs. */
    void process (const Source& source, float* left, float* right, int numSamples)
    {
        for (std::size_t i = 0; i < active.size();)
        {
            render (active[i], source, left, right, numSamples);

            if (active[i].age < active[i].grain.length)
            {
                ++i;
                continue;
            }

            active[i] = active.back();
            active.pop_back();
        }
    }

private:
    struct Active
    {
        Grain grain;
        int age;
        float rise, fall;                               // of the window for each sample
    };

    static void render (Active& a, const Source& source, float* left, float* right, int numSamples)
    {
        auto& grain = a.grain;
        const int first = std::min (grain.delay, numSamples), count = std::min (numSamples - first, grain.length - a.age);
        const auto speed = source.speedFor (grain.speed);
        grain.delay -= first;

        for (int n = first; n < first + count; ++n, ++a.age)
        {
            const float before = ((float) a.age + 0.5f) * a.rise, after = ((float) (grain.length - a.age) - 0.5f) * a.fall;
            const float level = GrainWindow::ramp (std::min (1.0f, std::min (before, after)));
            const auto frame = source.read (grain.position, speed);
            left[n] += level * grain.left * frame.left;
            right[n] += level * grain.right * frame.right;
            grain.position += grain.speed;
        }
    }

    std::vector<Active> active;
};
}
