#include "FaceBench.h"
#include "ui/devices/eq/EqBandCard.h"
#include "ui/devices/faces/EqualizerFace.h"
#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>

using namespace daw;
using namespace daw::ui;
using Catch::Approx;

namespace
{
struct Equalizer : daw::test::FaceBench
{
    Equalizer() : FaceBench ("eq") {}

    EqGraph& graph()                        { return *find<EqGraph> (*frame); }
    juce::Point<int> at (double hz, double db)
    {
        return { juce::roundToInt (FrequencyAxis { (float) graph().getWidth() }.xOf (hz)), juce::roundToInt ((float) graph().getHeight() * (0.5 - 0.5 * db / graph().decibelRange())) };
    }

    juce::Button& button (const juce::String& name)
    {
        juce::Button* found = nullptr;
        const std::function<void (juce::Component&)> look = [&] (juce::Component& parent)
        {
            for (auto* child : parent.getChildren())
            {
                if (auto* b = dynamic_cast<juce::Button*> (child); b != nullptr && b->isVisible() && b->getName() == name) found = b;
                look (*child);
            }
        };
        look (*frame);
        INFO (name);
        REQUIRE (found != nullptr);
        return *found;
    }

    void press (const juce::String& name)   { button (name).onClick(); frame->refresh(); }
};
}

TEST_CASE_METHOD (Equalizer, "the band chosen in the graph is the one below it", "[ui][devices][faces][eq]")
{
    CHECK (find<EqBandCard> (*frame) == nullptr);
    run ("device.set(d1, 'b1.on=on; b1.freq=100; b1.gain=4; b2.on=on; b2.freq=4000; b2.gain=-6')");
    graph().setCurrentBand (0);
    frame->refresh();
    REQUIRE (find<EqBandCard> (*frame) != nullptr);
    CHECK (find<EqBandCard> (*frame)->band == 0);

    click (graph(), at (4000, -6));
    frame->refresh();
    CHECK (find<EqBandCard> (*frame)->band == 1);

    press ("Band after");
    CHECK (find<EqBandCard> (*frame)->band == 0);
    press ("Band before");
    CHECK (find<EqBandCard> (*frame)->band == 1);

    // The one that is deleted leaves nothing to set.
    CHECK (graph().keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)));
    frame->refresh();
    CHECK (graph().usedBands() == std::vector<int> { 0 });
    CHECK (find<EqBandCard> (*frame) == nullptr);
}

TEST_CASE_METHOD (Equalizer, "new bands go where the others leave room", "[ui][devices][faces][eq]")
{
    press ("New band");
    CHECK (value ("b1.on") > 0.5f);
    CHECK (value ("b1.freq") == Approx (1000).epsilon (0.02));
    CHECK (find<EqBandCard> (*frame)->band == 0);

    const auto revision = session.revision();
    press ("New band");
    press ("New band");
    CHECK (session.revision() == revision + 2);
    CHECK (std::abs (std::log2 (value ("b2.freq") / value ("b1.freq"))) > 1.5);
    CHECK (std::abs (std::log2 (value ("b3.freq") / value ("b1.freq"))) > 1.0);
    CHECK (std::abs (std::log2 (value ("b3.freq") / value ("b2.freq"))) > 1.0);

    for (int i = 3; i < dsp::eq::numBands; ++i) press ("New band");
    CHECK (value ("b24.on") > 0.5f);
    CHECK_FALSE (button ("New band").isEnabled());
}

TEST_CASE_METHOD (Equalizer, "every page keeps its places with one band and with all of them", "[ui][devices][faces][eq]")
{
    for (int bands : { 0, 1, 24 })
    {
        while ((int) graph().usedBands().size() < bands) { graph().addBand(); frame->refresh(); }
        for (auto page : { Page::simple, Page::full })
        {
            INFO (bands << " bands, page " << (int) page);
            frame->setPage (page);
            frame->refresh();
            daw::test::checkPlaces (*frame);
        }
    }
}

TEST_CASE_METHOD (Equalizer, "a picture gives a band its shape", "[ui][devices][faces][eq]")
{
    run ("device.set(d1, 'b1.on=on; b1.gain=4')");
    graph().setCurrentBand (0);
    frame->refresh();
    auto& shapes = *find<EqShapes> (*frame);
    const auto cell = [&] (int place) { return juce::Point<int> (2 + (2 * place + 1) * (shapes.getWidth() - 4) / 18, shapes.getHeight() / 2); };

    const std::array expected { dsp::eq::BandType::lowCut, dsp::eq::BandType::lowShelf, dsp::eq::BandType::bell, dsp::eq::BandType::highShelf, dsp::eq::BandType::highCut,
                                dsp::eq::BandType::notch, dsp::eq::BandType::bandPass, dsp::eq::BandType::tilt, dsp::eq::BandType::allPass };
    for (std::size_t i = 0; i < expected.size(); ++i)
    {
        click (shapes, cell ((int) i));
        frame->refresh();
        CHECK (value ("b1.type") == (float) expected[i]);
    }
}

TEST_CASE ("what a band does is said in words", "[ui][devices][faces][eq]")
{
    using dsp::eq::BandType;
    CHECK (EqBandCard::effectOf (BandType::bell, 3000, 3, false) == "Brings words forward");
    CHECK (EqBandCard::effectOf (BandType::bell, 300, -3, false) == "Clears up mud");
    CHECK (EqBandCard::effectOf (BandType::bell, 300, 0, false) == "Changes nothing yet");
    CHECK (EqBandCard::effectOf (BandType::bell, 300, 0, true) == "Moves when it gets loud");
    CHECK (EqBandCard::effectOf (BandType::highShelf, 5000, 3, false) == "Adds air and shine");
    CHECK (EqBandCard::effectOf (BandType::lowCut, 60, 0, false) == "Takes away what is below");
}

TEST_CASE_METHOD (Equalizer, "the graph hears the device in the chain and in the window at once", "[ui][devices][faces][eq]")
{
    DeviceFrame second (view->state(), *view->state().scene.device (1));
    auto& other = *find<EqGraph> (second);
    prepare();
    frame->refresh();
    second.refresh();
    transport.play();
    playTone (0.5f, 40, [&] { second.refresh(); });

    const auto loudest = [] (const SpectrumLevels& levels) { return *std::ranges::max_element (levels); };
    CHECK (loudest (graph().spectrum().after()) > -40.0f);
    CHECK (loudest (other.spectrum().after()) > -40.0f);
}

TEST_CASE_METHOD (Equalizer, "the dot on Full doesn't light for what each band has on the simple page", "[ui][devices][faces][eq]")
{
    const auto& face = dynamic_cast<EqualizerFace&> (*frame->simplePage());
    const auto shown = frame->settingsShown();
    for (auto* id : { "b1.on", "b7.freq", "b24.dynamicRange", "mix" }) CHECK (face.isOnSimplePage (id, shown));
    for (auto* id : { "b1.slope", "b7.threshold", "phase", "gainScale" }) CHECK_FALSE (face.isOnSimplePage (id, shown));
}

TEST_CASE_METHOD (Equalizer, "the wheel turns the band under the pointer, and ends its change also if another band is chosen", "[ui][devices][faces][eq]")
{
    run ("device.set(d1, 'b1.on=on; b1.freq=100; b1.gain=4; b2.on=on; b2.freq=4000; b2.gain=-6')");
    graph().setCurrentBand (0);
    frame->refresh();
    const float first = value ("b1.q"), second = value ("b2.q");
    const auto p = at (4000, -6);
    graph().mouseWheelMove (event (graph(), p, p, 0), { 0.0f, 0.25f, false, false, false });
    CHECK (value ("b1.q") == first);
    CHECK (value ("b2.q") != second);

    // Nothing may stay open once its knob is gone, or no other change would be let in.
    graph().setCurrentBand (0);
    frame->refresh();
    run ("d1.b1.gain = 2");
    CHECK (value ("b1.gain") == Approx (2));
}
