#include "notation/Curve.h"
#include <catch2/catch_test_macros.hpp>
#include <random>

using namespace daw::notation;

namespace
{
std::string roundTrip (std::string_view text)
{
    const auto points = parseCurve (text);
    return points ? printCurve (*points) : "error: " + points.error().message;
}
}

TEST_CASE ("curves are read and written", "[curve]")
{
    CHECK (roundTrip ("1=-60dB 5=-6dB~.5 8.3=-6dB 9=-3dB_") == "1=-60dB 5=-6dB~.5 8.3=-6dB 9=-3dB_");
    CHECK (roundTrip ("  9=2\n1=On  ") == "1=On 9=2");
    CHECK (roundTrip ("1=5~-0.25 2=5~1 3=5~0") == "1=5~-.25 2=5_ 3=5");
    const std::string quoted = R"(1="Low Pass"_ 2="say \"hi\"")";       // raw text inside a macro confuses some compilers
    CHECK (roundTrip (quoted) == quoted);
    CHECK (roundTrip ("3=1 3=2") == "3=1 3=2");         // two at one place make a jump
    CHECK (roundTrip ("") == "");
}

TEST_CASE ("mistakes in curves are explained", "[curve]")
{
    for (auto text : { "5", "5=", "=3", "5=_", "5=1~2", "5=1~", "5=1~x", "5=\"open", "5=\"a\"b", "0=1", "5=1~.5.5" })
    {
        INFO (text);
        CHECK (! parseCurve (text));
    }
}

TEST_CASE ("random text never crashes the curve reader", "[curve]")
{
    std::mt19937 random (3);
    const std::string_view characters = "0159.=~_-\"\\ aHz+/t";

    for (int i = 0; i < 20000; ++i)
    {
        std::string text;
        for (auto n = random() % 24; n > 0; --n) text += characters[random() % characters.size()];
        if (const auto points = parseCurve (text)) CHECK (roundTrip (printCurve (*points)) == printCurve (*points));
    }
}
