#include "dsp/synth/Formula.h"
#include "dsp/core/Math.h"
#include "dsp/core/Numbers.h"
#include "dsp/core/Random.h"
#include <algorithm>
#include <cmath>

namespace daw::dsp
{
namespace
{
double fraction (double a)              { return a - std::floor (a); }

struct Function
{
    std::string_view name;
    int arguments;
    double (*run) (double, double, double);
};

/** The first ones have signs of their own, and can't be called by name. */
enum Special : std::uint8_t { constant, variable, negate, add, subtract, multiply, divide, power };

constexpr Function functions[]
{
    { {}, 0, nullptr },
    { {}, 0, nullptr },
    { {}, 1, [] (double a, double, double) { return -a; } },
    { {}, 2, [] (double a, double b, double) { return a + b; } },
    { {}, 2, [] (double a, double b, double) { return a - b; } },
    { {}, 2, [] (double a, double b, double) { return a * b; } },
    { {}, 2, [] (double a, double b, double) { return a / b; } },
    { {}, 2, [] (double a, double b, double) { return std::pow (a, b); } },
    { "sin", 1, [] (double a, double, double) { return std::sin (a); } },
    { "cos", 1, [] (double a, double, double) { return std::cos (a); } },
    { "tanh", 1, [] (double a, double, double) { return std::tanh (a); } },
    { "exp", 1, [] (double a, double, double) { return std::exp (a); } },
    { "log2", 1, [] (double a, double, double) { return std::log2 (a); } },
    { "sqrt", 1, [] (double a, double, double) { return std::sqrt (a); } },
    { "abs", 1, [] (double a, double, double) { return std::abs (a); } },
    { "floor", 1, [] (double a, double, double) { return std::floor (a); } },
    { "fract", 1, [] (double a, double, double) { return fraction (a); } },
    { "round", 1, [] (double a, double, double) { return std::round (a); } },
    { "odd", 1, [] (double a, double, double) { return std::abs (std::fmod (std::round (a), 2.0)); } },
    { "rand", 1, [] (double a, double, double) { return 0.5 + 0.5 * (double) Random::hash (17, (std::uint64_t) (std::int64_t) std::clamp (std::round (a), -1.0e15, 1.0e15)); } },
    { "sine", 1, [] (double a, double, double) { return std::sin (twoPi * a); } },
    { "saw", 1, [] (double a, double, double) { return 1.0 - 2.0 * fraction (a); } },
    { "tri", 1, [] (double a, double, double) { return 1.0 - 4.0 * std::abs (fraction (a + 0.25) - 0.5); } },
    { "min", 2, [] (double a, double b, double) { return std::min (a, b); } },
    { "max", 2, [] (double a, double b, double) { return std::max (a, b); } },
    { "mod", 2, [] (double a, double b, double) { return a - b * std::floor (a / b); } },
    { "every", 2, [] (double a, double b, double) { return std::abs (a / b - std::round (a / b)) < 1.0e-6 ? 1.0 : 0.0; } },
    { "step", 2, [] (double edge, double a, double) { return a >= edge ? 1.0 : 0.0; } },
    { "pulse", 2, [] (double a, double width, double) { return fraction (a) < width ? 1.0 : -1.0; } },
    { "bump", 3, [] (double a, double center, double width) { return std::exp (-0.5 * (a - center) * (a - center) / (width * width)); } },
    { "mix", 3, [] (double a, double b, double share) { return a + (b - a) * share; } },
};
}

/** Reads from left to right, one level of precedence in each function. */
class FormulaParser
{
public:
    FormulaParser (std::string_view t, std::string_view v) : text (t), rest (t), variables (v) {}

    Formula::Parsed parse()
    {
        sum();
        if (error.empty() && ! next().empty()) fail ("something is left over");
        if (! error.empty()) return { {}, error };
        return { std::move (formula), {} };
    }

private:
    const std::string_view text;
    std::string_view rest;
    const std::string_view variables;
    Formula formula;
    std::string error;
    int numWaiting = 0, numOpen = 0;

    /** What comes next, after any spaces. */
    std::string_view next()
    {
        rest = trimmed (rest);
        return rest;
    }

    bool take (char c)
    {
        if (next().empty() || rest.front() != c) return false;
        rest.remove_prefix (1);
        return true;
    }

    void fail (const std::string& what)
    {
        if (! error.empty()) return;
        const auto place = text.size() - rest.size();
        error = what + (rest.empty() ? " at the end" : " at character " + std::to_string (place + 1) + ", '" + std::string (rest.substr (0, 12)) + "'");
        rest = {};
    }

    void put (std::uint8_t function, double value = 0)
    {
        const int taken = function <= variable ? 0 : functions[function].arguments;
        numWaiting += 1 - taken;
        if (numWaiting > Formula::deepest) return fail ("too much inside of each other");
        formula.steps.push_back ({ function, value });
    }

    void sum()
    {
        product();
        for (;;)
        {
            if (take ('+'))      { product(); put (add); }
            else if (take ('-')) { product(); put (subtract); }
            else return;
        }
    }

    void product()
    {
        signedValue();
        for (;;)
        {
            if (take ('*'))      { signedValue(); put (multiply); }
            else if (take ('/')) { signedValue(); put (divide); }
            else return;
        }
    }

    /** -x^2 is -(x^2), as in mathematics. */
    void signedValue()
    {
        if (++numOpen > 64) return fail ("too much inside of each other");
        if (take ('-'))      { signedValue(); put (negate); }
        else if (take ('+')) signedValue();
        else
        {
            value();
            if (take ('^')) { signedValue(); put (power); }
        }
        --numOpen;
    }

    void value()
    {
        if (take ('('))
        {
            sum();
            if (! take (')')) fail ("a bracket is not closed");
            return;
        }

        if (next().empty()) return fail ("a number is missing");
        if (const char c = rest.front(); (c >= '0' && c <= '9') || c == '.')
        {
            if (const auto number = takeNumber (rest)) return put (constant, *number);
            return fail ("this is not a number");
        }

        std::size_t length = 0;
        while (length < rest.size() && ((rest[length] >= 'a' && rest[length] <= 'z') || (length > 0 && rest[length] >= '0' && rest[length] <= '9'))) ++length;
        const auto name = rest.substr (0, length);

        if (const auto place = variables.find (name); length == 1 && place != std::string_view::npos) { rest.remove_prefix (1); return put (variable, (double) place); }
        if (name == "pi")   { rest.remove_prefix (2); return put (constant, pi); }
        if (name == "e")    { rest.remove_prefix (1); return put (constant, std::exp (1.0)); }

        for (std::size_t f = power + 1; f < std::size (functions); ++f)
            if (functions[f].name == name)
            {
                rest.remove_prefix (length);
                if (! take ('(')) return fail (std::string (name) + " needs a bracket");
                for (int i = 0; i < functions[f].arguments; ++i)
                {
                    if (i > 0 && ! take (',')) return fail (std::string (name) + " needs " + std::to_string (functions[f].arguments) + " values");
                    sum();
                }
                if (! take (')')) return fail (std::string (name) + " is not closed");
                return put ((std::uint8_t) f);
            }

        fail ("unknown name or sign");
    }
};

Formula::Parsed Formula::parse (std::string_view text, std::string_view variables)   { return FormulaParser (text, variables).parse(); }

double Formula::run (std::array<double, 2> given) const
{
    std::array<double, deepest + 1> stack {};
    std::size_t top = 0;

    for (auto& s : steps)
    {
        if (s.function == constant)         { stack[top++] = s.value; continue; }
        if (s.function == variable)         { stack[top++] = given[(std::size_t) s.value]; continue; }

        const auto& f = functions[s.function];
        top -= (std::size_t) f.arguments;
        const double result = f.run (stack[top], f.arguments > 1 ? stack[top + 1] : 0.0, f.arguments > 2 ? stack[top + 2] : 0.0);
        stack[top++] = std::isfinite (result) ? result : 0.0;
    }

    return top > 0 ? stack[0] : 0.0;
}
}
