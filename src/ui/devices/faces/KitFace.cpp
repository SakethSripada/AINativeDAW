#include "KitFace.h"

namespace daw::ui
{
KitFace::KitFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (keys);
    addKnobs ({ { "velocity", "Velocity" }, { "variation", "Variation" }, { "tune", "Tune" }, { "width", "Width" } });
    keys.onChoose = [this] (int pad)
    {
        resized();
        page (pad).refresh();
    };
}

PadPage& KitFace::page (int pad)
{
    auto& p = pages[(std::size_t) pad];
    if (p == nullptr) p = std::make_unique<PadPage> (device, (std::size_t) pad);
    return *p;
}

void KitFace::layOut (Page p, juce::Point<int> size)
{
    if (p == Page::docked)
    {
        putComponent (keys, { 8, 38, 440, size.y - 46 });
        putComponent (page (keys.chosen()), { 458, 38, size.x - 466, size.y - 46 });
        return;
    }

    if (p == Page::simple)
    {
        putComponent (keys, { 12, 48, 536, 376 });
        putGroup ({ 12, 434, 536, 90 }, "The whole kit");
        putKnobs ({ 130, 498, 412, 0 }, Knob::Size::medium, { "velocity", "variation", "tune", "width" });
        putGroup ({ 558, 48, 290, 476 }, "");
        putComponent (page (keys.chosen()), { 568, 50, 270, 468 });
        return;
    }

    if (table == nullptr) table = std::make_unique<DrumTable> (device);
    putComponent (*table, { 12, 42, 836, 414 });
    putGroup ({ 12, 462, 836, 64 }, "The whole kit");
    putKnobs ({ 140, 502, 400, 0 }, Knob::Size::bar, { "velocity", "variation", "tune", "width" });
}

void KitFace::refresh()
{
    DeviceFace::refresh();
    if (page (keys.chosen()).isVisible()) page (keys.chosen()).refresh();
    if (table != nullptr && table->isVisible()) table->refresh();
}
}
