#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace daw::dsp
{
/** A formula of up to two variables, written as people do: "tanh((1 + 9*x) * sine(p))".

    It has + - * / ^ and brackets, pi and e, and these functions. Of a number: sin, cos, tanh, exp, log2,
    sqrt, abs, floor, fract, round, odd (1 for odd whole numbers) and rand (always the same value from 0 to 1
    for a number). Of a phase in cycles: sine, saw, tri. And min, max, mod, every (h, n), which is 1 at every
    nth number, step (edge, a), pulse (phase, width), bump (a, center, width), mix (a, b, share). */
class Formula
{
public:
    struct Parsed;

    /** The variables are single letters, which run() then gets in this order. */
    static Parsed parse (std::string_view text, std::string_view variables);

    /** Never fails. What can't be worked out, such as 1/0, is 0. */
    double run (std::array<double, 2> variables) const;

    /** How many numbers, names and signs it has, which is how long run() takes. */
    std::size_t length() const                  { return steps.size(); }

private:
    friend class FormulaParser;
    static constexpr int deepest = 32;                  // values that wait for others at once

    struct Step { std::uint8_t function = 0; double value = 0; };
    std::vector<Step> steps;                            // each takes what it needs from a stack and leaves its result
};

struct Formula::Parsed
{
    Formula formula;
    std::string error {};                               // empty when the text is right
};
}
