#include "Rack.h"
#include "ui/devices/views/RotaryView.h"

using namespace daw;
using namespace daw::ui;
using daw::test::Rack;
using daw::test::UiFixture;

namespace
{
struct RotaryRack : Rack
{
    RotaryRack() : Rack ("d = device.add(a, 'rotary')\nd.width = 100\nd.distance = 20") {}

    CabinetDisplay& cabinet()
    {
        for (auto* child : body (1).getChildren())
            if (auto* found = dynamic_cast<CabinetDisplay*> (child)) return *found;
        throw std::runtime_error ("The rotary speaker shows no cabinet");
    }

    bool isMicrophone (juce::Point<int> p)      { return cabinet().hintAt (p, {}).subject == "Microphones"; }

    /** The middle of where one can take hold of it. */
    juce::Point<int> microphone()
    {
        juce::Rectangle<int> area;
        for (int y = 0; y < cabinet().getHeight(); ++y)
            for (int x = 0; x < cabinet().getWidth(); ++x)
                if (isMicrophone ({ x, y })) area = area.isEmpty() ? juce::Rectangle<int> (x, y, 1, 1) : area.getUnion ({ x, y, 1, 1 });
        return area.getCentre();
    }
};
}

TEST_CASE_METHOD (RotaryRack, "the microphones of the rotary speaker stay under the mouse", "[ui][devices][rotary]")
{
    for (juce::Point<int> way : { juce::Point<int> (20, 0), { -10, 60 }, { -60, 10 } })
    {
        const auto from = microphone(), to = from + way;
        INFO ("from " << from.toString() << " by " << way.toString());
        UiFixture::drag (cabinet(), from, to);
        frame();
        CHECK (microphone().getDistanceFrom (to) <= 2);
    }
}
