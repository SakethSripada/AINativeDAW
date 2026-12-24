#include "dsp/devices/mallet/MalletModels.h"
#include "dsp/core/Math.h"

namespace daw::dsp::mallet
{
namespace
{
/** Tubes, struck at the top. A free tube has modes at the squares of 3.011, 5, 7, 9 and so on, and one
    hears a note half as high as the fourth, which nothing in the tube plays. */
constexpr double tube (double root)             { return root * root / 40.5; }

constexpr Build builds[]
{
    // Marimba: the arch under the bar tunes the second mode two octaves up, and the third a tenth above that.
    { Shape::freeBar, { { { 1, 1, 1.5f }, { 3.98, 0.42f, 0.35f }, { 9.9, 0.28f, 0.12f }, { 18.2, 0.12f, 0.05f } } }, 0.85, 0.0014, 0.45, 0, 0.62f,
      700, 0.018, 0.16f, { { { 180, 0.10f, 60 }, { 410, 0.06f, 110 } } } },

    // Vibraphone: tuned like the marimba, but of aluminum, which rings for many seconds.
    { Shape::freeBar, { { { 1, 1, 14 }, { 4.0, 0.34f, 3.2f }, { 10.1, 0.22f, 0.9f }, { 18.8, 0.10f, 0.35f } } }, 0.55, 0.0011, 0.4, 0, 0.46f,
      900, 0.012, 0.08f, {} },

    // Xylophone: rosewood with the second mode at a twelfth, and hard sticks.
    { Shape::freeBar, { { { 1, 1, 0.75f }, { 3.0, 0.62f, 0.32f }, { 6.1, 0.45f, 0.13f }, { 10.4, 0.25f, 0.06f } } }, 0.8, 0.00055, 0.35, 0, 0.66f,
      1700, 0.010, 0.22f, { { { 240, 0.08f, 80 }, { 620, 0.05f, 150 } } } },

    // Glockenspiel: plain steel bars, so the modes are those of an even free bar.
    { Shape::freeBar, { { { 1, 1, 9 }, { 2.756, 0.50f, 4 }, { 5.404, 0.40f, 1.8f }, { 8.933, 0.26f, 0.8f }, { 13.34, 0.14f, 0.4f } } }, 0.5, 0.00035, 0.25, 0, 0.46f,
      4200, 0.006, 0.14f, {} },

    // Kalimba: flat tines over a bridge, plucked with the thumb, on a hollow box.
    { Shape::fixedBar, { { { 1, 1, 2.2f }, { 5.7, 0.24f, 0.32f }, { 14.6, 0.12f, 0.09f } } }, 0.55, 0.0012, 0.4, 0, 0.66f,
      1500, 0.014, 0.24f, { { { 172, 0.22f, 26 }, { 318, 0.16f, 38 }, { 590, 0.10f, 70 }, { 1130, 0.05f, 150 } } } },

    // Music box: the teeth of a steel comb, bars fixed at one end.
    { Shape::fixedBar, { { { 1, 1, 3.6f }, { 6.267, 0.34f, 0.9f }, { 17.55, 0.20f, 0.25f } } }, 0.45, 0.0004, 0.25, 0, 0.56f,
      5200, 0.005, 0.10f, { { { 520, 0.08f, 90 }, { 1240, 0.09f, 170 }, { 2300, 0.05f, 300 } } } },

    // Tubular bells: see tube(). The lowest modes hardly reach the air.
    { Shape::round, { { { tube (5), 0.10f, 11 }, { tube (7), 0.30f, 11 }, { tube (9), 0.85f, 10 }, { tube (11), 0.90f, 8 }, { tube (13), 0.70f, 5.5f }, { tube (15), 0.45f, 3.5f },
                        { tube (17), 0.30f, 2.2f }, { tube (19), 0.20f, 1.4f } } }, 0.35, 0.00055, 0.2, 0.5, 0.34f,
      2600, 0.012, 0.10f, {} },

    // Church bell, tuned the usual way: hum, prime, minor third, fifth, nominal, tenth, twelfth and double octave.
    { Shape::round, { { { 0.5, 0.42f, 26 }, { 1.0, 0.70f, 13 }, { 1.2, 0.85f, 10 }, { 1.5, 0.28f, 6 }, { 2.0, 1.00f, 6 }, { 2.52, 0.40f, 3 }, { 3.0, 0.60f, 2.8f }, { 4.17, 0.45f, 1.6f } } },
      0.45, 0.0008, 0.3, 0.7, 0.30f, 1900, 0.020, 0.12f, {} },

    // Glass: the rim of a wine glass bends in ever more waves, at nearly the squares of whole numbers.
    { Shape::round, { { { 1, 1, 5 }, { 2.32, 0.52f, 2.6f }, { 4.25, 0.42f, 1.4f }, { 6.63, 0.30f, 0.8f }, { 9.38, 0.20f, 0.45f } } }, 0.55, 0.0005, 0.3, 0.9, 0.50f,
      5000, 0.006, 0.10f, {} },

    // Steel drum: each field is hammered so that its octave and twelfth are in tune, and its neighbors ring along.
    { Shape::round, { { { 1, 1, 1.5f }, { 2.0, 0.78f, 1.3f }, { 3.0, 0.42f, 0.8f }, { 4.02, 0.32f, 0.6f }, { 5.06, 0.18f, 0.4f }, { 6.9, 0.12f, 0.25f } } }, 0.5, 0.0016, 0.35, 2.2, 0.52f,
      1200, 0.016, 0.14f, { { { 210, 0.05f, 50 }, { 540, 0.05f, 90 } } } },

    // Harp: long gut strings, plucked softly near the middle, on a large soundboard.
    { Shape::string, {}, 0.45, 0.00075, 0.2, 0.12, 0.34f, 900, 0.020, 0.10f,
      { { { 142, 0.20f, 30 }, { 236, 0.24f, 42 }, { 345, 0.20f, 55 }, { 510, 0.14f, 80 }, { 790, 0.10f, 130 }, { 1240, 0.06f, 220 } } }, 4.0e-5, 5.5, 0.9, 1.35 },

    // Classical guitar: the air in the box at 100 Hz, the top at 200.
    { Shape::string, {}, 0.4, 0.00045, 0.1, 0.15, 0.36f, 1500, 0.016, 0.16f,
      { { { 101, 0.30f, 9 }, { 204, 0.34f, 16 }, { 268, 0.16f, 20 }, { 405, 0.16f, 28 }, { 555, 0.12f, 40 }, { 960, 0.09f, 90 } } }, 5.0e-5, 3.2, 1.6, 1.15 },

    // Steel-string guitar, with a pick.
    { Shape::string, {}, 0.35, 0.00020, 0.05, 0.22, 0.32f, 3200, 0.010, 0.16f,
      { { { 98, 0.24f, 9 }, { 188, 0.28f, 16 }, { 285, 0.16f, 24 }, { 420, 0.14f, 34 }, { 690, 0.10f, 60 }, { 1350, 0.08f, 140 } } }, 9.0e-5, 6.5, 0.55, 1.0 },

    // Long zither: silk or steel over movable bridges on a hollow log, plucked with a pick close to one end.
    { Shape::string, {}, 0.3, 0.00022, 0.05, 0.35, 0.33f, 2600, 0.012, 0.20f,
      { { { 118, 0.16f, 22 }, { 262, 0.20f, 34 }, { 430, 0.18f, 48 }, { 720, 0.16f, 80 }, { 1180, 0.12f, 140 }, { 2100, 0.08f, 260 } } }, 1.6e-4, 2.6, 1.3, 1.0 },

    // Violins played with the finger: the string is short and its bridge takes the sound out quickly.
    { Shape::string, {}, 0.5, 0.00060, 0.15, 0.20, 0.42f, 1300, 0.018, 0.14f,
      { { { 275, 0.34f, 18 }, { 450, 0.36f, 26 }, { 540, 0.36f, 30 }, { 950, 0.18f, 70 }, { 1500, 0.12f, 130 }, { 2450, 0.18f, 420 } } }, 7.0e-5, 0.85, 5.5, 1.1 }
};

static_assert (std::size (builds) == std::size (modelNames));

/** The movement of a bar that is free at the end from which `place`, 0 to 1, is counted. */
double freeEnd (int mode, double place)
{
    constexpr double roots[] { 4.7300, 7.8532, 10.9956, 14.1372, 17.2788, 20.4204, 23.5619, 26.7035 };
    const double x = roots[mode] * place;
    return std::exp (-x) + std::cos (x) - std::sin (x);
}
}

const Build& buildOf (int model)        { return builds[(std::size_t) model]; }

double shapeAt (Shape shape, int mode, double position)
{
    switch (shape)
    {
        case Shape::freeBar:
        {
            // Nobody strikes exactly in the middle or on the rope that holds the bar.
            const double usual = freeEnd (mode, 0.32), here = freeEnd (mode, 0.48 - 0.4 * position);
            return std::clamp (here / (std::abs (usual) + 0.25), -1.8, 1.8);
        }

        case Shape::fixedBar:   return mode == 0 ? 1.0 : std::exp2 ((position - 0.4) * 2.0);
        case Shape::round:      return mode == 0 ? 1.0 : std::exp2 ((position - 0.4) * 0.6 * mode);
        case Shape::string:     break;
    }

    // Half of the string is at 0, and a tenth from the bridge is close to the end.
    const double place = 0.5 - 0.45 * position;
    return std::sin (pi * (mode + 1) * place);
}
}
