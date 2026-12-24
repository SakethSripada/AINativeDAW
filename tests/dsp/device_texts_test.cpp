#include "dsp/control/PointCurve.h"
#include "dsp/core/Numbers.h"
#include "dsp/devices/wavetable/Parameters.h"
#include "dsp/synth/Connections.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

using namespace daw::dsp;
using Catch::Approx;

TEST_CASE ("numbers in texts are read and printed the same way everywhere", "[dsp][texts]")
{
    CHECK (readNumber ("-.5") == -0.5);
    CHECK (readNumber ("3/16") == 0.1875);
    for (auto* wrong : { "", ".", "-", "1.2.3", "1/0", "2x", "1/" }) { INFO (wrong); CHECK (! readNumber (wrong)); }

    CHECK (printNumber (0.5, 3) == ".5");
    CHECK (printNumber (-12.0, 2) == "-12");
    CHECK (printNumber (1.0349, 2) == "1.03");
    CHECK (printNumber (0.9999, 2) == "1");
    CHECK (printNumber (-0.001, 2) == "0");
    CHECK (printNumber (10.05, 3) == "10.05");
}

TEST_CASE ("a point curve bends, holds and stands still at its ends", "[dsp][texts]")
{
    const auto curve = PointCurve::parse (".75=1 0=-1 .25=1~.5 .5=0_").curve;
    CHECK (curve.points().size() == 4);
    CHECK (curve.valueAt (0.125) == Approx (0.0f).margin (1.0e-6));
    CHECK (curve.valueAt (0.3) > 0.85f);                    // bent upwards from its first point: it starts slowly
    CHECK (curve.valueAt (0.499) < 0.05f);
    CHECK (curve.valueAt (0.7) == 0.0f);
    CHECK (curve.valueAt (0.9) == 1.0f);
    CHECK (PointCurve::parse (".5=1").curve.valueAt (0.1) == 1.0f);

    // Two points in one place are a jump.
    const auto jump = PointCurve::parse ("0=0 .5=0 .5=1 1=1").curve;
    CHECK (jump.valueAt (0.49) == 0.0f);
    CHECK (jump.valueAt (0.5) == 1.0f);
}

TEST_CASE ("a point curve is written as it was read", "[dsp][texts]")
{
    for (auto* text : { "0=1", "0=-1 .25=1~.5 .5=.2_ 1=-1", "0=0~-.25 1/3=1 2/3=-.5 1=0", ".0625=1 .1875=-.125" })
    {
        const auto parsed = PointCurve::parse (text);
        INFO (parsed.error);
        CHECK (parsed.curve.toString() == text);
        CHECK (PointCurve::parse (parsed.curve.toString()).curve == parsed.curve);
    }

    const auto error = [] (std::string_view text) { return PointCurve::parse (text).error; };
    CHECK (error ("0=1 .5") == "'.5' has no value; write points like .5=1, .5=1~.3 or .5=1_");
    CHECK (error ("2=1") == "'2=1' has no place from 0 to 1 in front");
    CHECK (error ("0=1.5") == "'0=1.5' needs a value from -1 to 1");
    CHECK (error ("0=1~3") == "'0=1~3' bends by something outside -1 to 1");
    CHECK (error (" ") == "a curve needs at least one point, such as 0=1");
    CHECK (PointCurve::parse ("0=200", 0, 200).error.empty());
}

TEST_CASE ("connections are written in the units of what they move", "[dsp][texts]")
{
    const auto& table = wavetable::parameterTable();
    const auto again = [&] (std::string_view text)
    {
        const auto parsed = polysynth::parseConnections (table, text);
        return parsed.list != nullptr ? polysynth::printConnections (table, *parsed.list) : "! " + parsed.error;
    };

    for (auto* text : { "LFO 1 > filter1.cutoff 2oct", "Envelope 2 > pitch -12st via Velocity curve 30%", "Macro 1 > osc1.level 6dB, Note > env2.decay x.25 via Mod wheel",
                        ", LFO 6 > osc2.fine 20ct,, Random 2 > osc1.position 33%", "Velocity > filter2.cutoff .125oct", "" })
        CHECK (again (text) == text);

    CHECK (again ("lfo1>Filter1.Cutoff 2OCT , env 2 > osc1.pitch 1st") == "LFO 1 > filter1.cutoff 2oct, Envelope 2 > osc1.pitch 1st");

    const auto parsed = polysynth::parseConnections (table, "LFO 1 > pitch 12st, LFO 1 > env1.decay x2");
    CHECK (parsed.list->slots[0].amount == Approx (0.25));
    CHECK (parsed.list->slots[1].amount == Approx (1 / std::log2 (30000.0)));

    CHECK (again ("LFO 1 filter1.cutoff 2oct") == "! 'LFO 1 filter1.cutoff 2oct': write it as LFO 1 > filter1.cutoff 2oct");
    CHECK (again ("LFO 9 > pitch 1st") == "! 'LFO 9 > pitch 1st': there is no source 'LFO 9'");
    CHECK (again ("LFO 1 > pich 1st") == "! 'LFO 1 > pich 1st': nothing can move 'pich'");
    CHECK (again ("LFO 1 > filter1.cutoff 200Hz") == "! 'LFO 1 > filter1.cutoff 200Hz': filter1.cutoff needs an amount such as 2oct");
    CHECK (again ("LFO 1 > osc1.level 80dB") == "! 'LFO 1 > osc1.level 80dB': osc1.level moves by at most 66dB");
    CHECK (again ("LFO 1 > env1.decay 2") == "! 'LFO 1 > env1.decay 2': env1.decay needs an amount such as x2 or x.5");
    CHECK (again ("LFO 1 > pitch 1st now") == "! 'LFO 1 > pitch 1st now': 'now' is not expected there; after the amount only via and curve can follow");
}
