#include "DrumFace.h"

namespace daw::ui
{
namespace
{
std::vector<ChoiceGrid::Row> modelRows()
{
    return { { {}, { { 0, "Kick", "M4 12a8 8 0 1 0 16 0a8 8 0 1 0 -16 0zM9.5 12a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0 -5 0z" },
                     { 1, "Snare", "M4 8a8 3 0 1 0 16 0a8 3 0 1 0 -16 0zM4 8v7a8 3 0 0 0 16 0V8M7 13l2 4 2-4 2 4 2-4 2 4" },
                     { 2, "Clap", "M8 20 5 12l2-1 3 4V5l2 0 1 6 1-7 2 0 0 8 2-5 2 1-3 10-3 4z" } } },
             { {}, { { 3, "Closed hat", "M3 9.5a9 2 0 0 1 18 0zM3 11.5a9 2 0 0 0 18 0zM12 4v3.5M12 13.5V22" },
                     { 4, "Open hat", "M3 7a9 2.4 0 0 1 18-2zM3 13a9 2 0 0 0 18 0zM12 15V22M12 8v5" },
                     { 5, "Rim", "M4 14a8 3 0 1 0 16 0a8 3 0 1 0 -16 0zM4 14v4a8 3 0 0 0 16 0v-4M3 5l15 8" } } },
             { {}, { { 6, "Tom", "M5 7a7 2.6 0 1 0 14 0a7 2.6 0 1 0 -14 0zM5 7v10a7 2.6 0 0 0 14 0V7M8 19.5V22M16 19.5V22" },
                     { 7, "Perc", "M6 5a6 2.2 0 1 0 12 0a6 2.2 0 1 0 -12 0zM6 5l2.5 15h7L18 5M7 10h10" },
                     { 8, "Cowbell", "M8 5h8l3 14H5zM10 5V2.5h4V5" } } } };
}
}

DrumFace::DrumFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d)), models (device, "model", modelRows())
{
    for (auto* c : std::initializer_list<juce::Component*> { &models, &hit, &pad }) addAndMakeVisible (c);
    addKnobs ({ { "length", "Length" }, { "snap", "Snap" }, { "body", "Body" }, { "noise", "Noise" }, { "brightness", "Bright" }, { "drive", "Drive" },
                { "transpose", "Transpose" }, { "tune", "Tune" }, { "width", "Width" }, { "pan", "Pan" }, { "velocity", "Velocity" }, { "variation", "Variation" } });
    addChoice ("mode", "Mode");
}

void DrumFace::refresh()
{
    DeviceFace::refresh();
    models.refresh();
}

void DrumFace::layOut (Page page, juce::Point<int> size)
{
    const bool isDocked = page == Page::docked;
    if (isDocked)
    {
        const int extra = size.y - 300;
        models.setRowHeight ((156 + extra - 2 * ChoiceGrid::rowGap) / 3);
        putComponent (models, { 8, 38, 176, 156 + extra });
        putComponent (hit, { 192, 38, size.x - 200, 156 + extra });
        putKnobs ({ 8, 264 + extra, size.x - 16, 0 }, Knob::Size::medium, { "length", "snap", "body", "noise", "brightness", "drive", "transpose" });
        return;
    }

    const bool isSimple = page == Page::simple;
    const int height = isSimple ? 264 : 206;
    models.setRowHeight ((height - 2 * ChoiceGrid::rowGap) / 3);
    putComponent (models, { 12, 48, 246, height });
    putComponent (hit, { 268, 48, isSimple ? 420 : 390, height });
    putComponent (pad, { isSimple ? 698 : 668, 48, isSimple ? 170 : 200, height });
    if (isSimple) return putKnobs ({ 12, 410, 856, 0 }, Knob::Size::large, { "length", "snap", "body", "noise", "brightness", "drive", "transpose" });

    putGroup ({ 12, 264, 500, 96 }, "Sound");
    putKnobs ({ 16, 336, 492, 0 }, Knob::Size::medium, { "length", "snap", "body", "noise", "brightness", "drive" });
    putGroup ({ 522, 264, 346, 96 }, "Pitch");
    putKnobs ({ 526, 336, 180, 0 }, Knob::Size::medium, { "transpose", "tune" });
    putGroup ({ 12, 370, 500, 96 }, "Playing");
    putKnobs ({ 16, 442, 180, 0 }, Knob::Size::medium, { "velocity", "variation" });
    put ("mode", { 230, 408, 180, 24 });
    putGroup ({ 522, 370, 346, 96 }, "Place");
    putKnobs ({ 526, 442, 180, 0 }, Knob::Size::medium, { "width", "pan" });
}
}
