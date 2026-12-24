#include "UiFixture.h"
#include "ui/controls/CurveEditor.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using daw::dsp::PointCurve;
using daw::test::UiFixture;
using daw::ui::CurveEditor;
using Catch::Approx;

namespace
{
struct Editor
{
    CurveEditor editor { "Shape" };
    int begun = 0, kept = 0, dropped = 0;

    explicit Editor (const char* text)
    {
        editor.setSize (416, 216);                  // 400 by 200 inside the margin
        editor.setGrid (8);
        editor.setCurve (PointCurve::parse (text).curve);
        editor.onBegin = [this] { ++begun; };
        editor.onEnd = [this] (bool shouldKeep) { ++(shouldKeep ? kept : dropped); };
    }

    juce::Point<int> at (double place, float value) const       { return editor.positionOf (place, value).roundToInt(); }
    std::string text() const                                    { return editor.curve().toString(); }

    void doubleClick (juce::Point<int> p)
    {
        UiFixture::click (editor, p);
        editor.mouseDoubleClick (UiFixture::event (editor, p, p, juce::ModifierKeys::leftButtonModifier, 2));
    }
};

constexpr int left = juce::ModifierKeys::leftButtonModifier, right = juce::ModifierKeys::rightButtonModifier;
}

TEST_CASE ("points of a curve are added on the grid, moved between their neighbours and deleted", "[ui][curve]")
{
    Editor e ("0=-1 1=1");
    e.doubleClick (e.at (0.26, 0.5f));
    CHECK (e.text() == "0=-1 .25=.5 1=1");

    UiFixture::drag (e.editor, e.at (0.25, 0.5f), e.at (0.63, -0.5f));
    CHECK (e.text() == "0=-1 .625=-.5 1=1");

    // Not past the end, and the ends stay where they are.
    UiFixture::drag (e.editor, e.at (0.625, -0.5f), e.at (1.2, 0.5f));
    CHECK (e.text() == "0=-1 1=.5 1=1");
    UiFixture::drag (e.editor, e.at (0, -1), e.at (0.5, 0.25f));
    CHECK (e.text() == "0=.25 1=.5 1=1");

    UiFixture::click (e.editor, e.at (1, 0.5f), right);
    CHECK (e.text() == "0=.25 1=1");
    CHECK (e.begun == e.kept + e.dropped);
}

TEST_CASE ("Alt ignores the grid and Shift moves finely", "[ui][curve]")
{
    Editor e ("0=0 .5=0 1=0");
    UiFixture::drag (e.editor, e.at (0.5, 0), e.at (0.56, 0.5f), left | juce::ModifierKeys::altModifier);
    CHECK (e.editor.curve().points()[1].at == Approx (0.56).margin (0.003));

    Editor fine ("0=0 .5=0 1=0");
    UiFixture::drag (fine.editor, fine.at (0.5, 0), fine.at (0.5, 0.5f), left | juce::ModifierKeys::shiftModifier);
    CHECK (fine.editor.curve().points()[1].value == Approx (0.05).margin (0.005));
}

TEST_CASE ("dragging a line up bends it up, whether it rises or falls", "[ui][curve]")
{
    for (auto* text : { "0=-1 1=1", "0=1 1=-1" })
    {
        INFO (text);
        Editor e (text);
        UiFixture::drag (e.editor, e.at (0.5, 0), e.at (0.5, 0.5f));
        CHECK (e.editor.curve().points().size() == 2);
        CHECK (e.editor.curve().valueAt (0.5) > 0.2f);
    }
}

TEST_CASE ("steps are drawn over a curve without changing the rest", "[ui][curve]")
{
    Editor e ("0=0 1=0");
    e.editor.setGrid (4);
    UiFixture::drag (e.editor, e.at (0.3, 0.5f), e.at (0.7, 0.5f), left | juce::ModifierKeys::commandModifier);
    CHECK (e.editor.curve().valueAt (0.3) == Approx (0.5f));
    CHECK (e.editor.curve().valueAt (0.7) == Approx (0.5f));
    CHECK (e.editor.curve().valueAt (0.2) == Approx (0.0f).margin (0.51));
    CHECK (e.editor.curve().valueAt (0.76) == Approx (0.0f));
    CHECK (e.kept == 1);
}

TEST_CASE ("a drag that is cancelled leaves the curve as it was", "[ui][curve]")
{
    Editor e ("0=-1 1=1");
    UiFixture::drag (e.editor, e.at (1, 1), e.at (1, 0), left, false);
    CHECK (e.text() == "0=-1 1=0");

    e.editor.setCurve (PointCurve::parse ("0=.5").curve);           // what the owner shows meanwhile is not taken
    CHECK (e.text() == "0=-1 1=0");
    e.editor.cancelDrag();
    CHECK (e.text() == "0=-1 1=1");
    CHECK (e.dropped == 1);
}

TEST_CASE ("the chosen point follows the keys", "[ui][curve]")
{
    Editor e ("0=0 .3=0 1=0");
    UiFixture::click (e.editor, e.at (0.3, 0));
    CHECK (e.editor.keyPressed (juce::KeyPress (juce::KeyPress::rightKey)));
    CHECK (e.editor.keyPressed (juce::KeyPress (juce::KeyPress::upKey)));
    CHECK (e.text() == "0=0 .375=.1 1=0");
    CHECK (e.editor.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)));
    CHECK (e.text() == "0=0 1=0");
    CHECK_FALSE (e.editor.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)));
}
