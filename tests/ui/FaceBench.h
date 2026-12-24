#pragma once

#include "UiFixture.h"
#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/ReductionDial.h"
#include "ui/devices/displays/StepRows.h"
#include "ui/devices/frame/DeviceWindow.h"
#include <catch2/catch_test_macros.hpp>

namespace daw::test
{
/** One device on a track, as its window shows it. */
struct FaceBench : UiFixture
{
    explicit FaceBench (const std::string& type) : UiFixture ("t = track.add('One')\ndevice.add(t, '" + type + "')")
    {
        INFO (problem);
        REQUIRE (problem.empty());
        frame = std::make_unique<ui::DeviceFrame> (view->state(), *view->state().scene.device (1));
        frame->setSize (frame->idealSize().x, frame->idealSize().y);
        frame->refresh();
    }

    ~FaceBench()                            { frame.reset(); }

    ui::ShownDevice& device()               { if (shown == nullptr) shown = std::make_unique<ui::ShownDevice> (view->state(), 1); return *shown; }
    float value (std::string_view id)       { return device().value (id); }
    te::Plugin& plugin()                    { return *session.project().device (1); }
    void run (const std::string& script)    { const auto done = session.run (script, {}); INFO ((done ? std::string() : done.error().message)); REQUIRE (done); frame->refresh(); }

    ui::DeviceFace& face()                  { return dynamic_cast<ui::DeviceFace&> (*frame->simplePage()); }

    template <class Display>
    Display& display()                      { auto* found = find<Display> (*frame); REQUIRE (found != nullptr); return *found; }

    /** Where a handle of a display is, found as the pointer finds it: by its name in the hint. */
    static std::optional<juce::Point<int>> handle (ui::DeviceDisplay& d, const juce::String& name)
    {
        int left = 1 << 20, top = 1 << 20, right = -1, bottom = -1;
        for (int y = 0; y < d.getHeight(); y += 2)
            for (int x = 0; x < d.getWidth(); x += 2)
                if (d.hintAt ({ x, y }, {}).subject == name) { left = juce::jmin (left, x); right = juce::jmax (right, x); top = juce::jmin (top, y); bottom = juce::jmax (bottom, y); }
        if (right < 0) return {};

        // The middle can belong to another one that is nearer, so take the closest place that is its own.
        const juce::Point<int> middle ((left + right) / 2, (top + bottom) / 2);
        std::optional<juce::Point<int>> best;
        for (int y = top; y <= bottom; ++y)
            for (int x = left; x <= right; ++x)
                if (d.hintAt ({ x, y }, {}).subject == name && (! best || best->getDistanceSquaredFrom (middle) > juce::Point<int> (x, y).getDistanceSquaredFrom (middle))) best = juce::Point<int> (x, y);
        return best;
    }

    void dragHandle (ui::DeviceDisplay& d, const juce::String& name, juce::Point<int> by)
    {
        INFO (name);
        const auto at = handle (d, name);
        REQUIRE (at.has_value());
        drag (d, *at, *at + by);
        frame->refresh();
    }

    /** Nothing prepares a device without a sound card. */
    void prepare()
    {
        auto& processor = *device().processor<dsp::Processor>();
        for (int i = 0; i < device().numParameters(); ++i) processor.setParameter ((std::size_t) i, device().value (i));
        processor.prepare ({ 48000.0, 512 });
        processor.reset();
        position = 0;
    }

    /** Blocks of a steady tone, each followed by a refresh. The device hears that the song plays if it does. `step` is the angle from one sample to the next. */
    void playTone (float amplitude, int blocks, const std::function<void()>& afterEach = {}, float step = 0.05f)
    {
        auto& processor = *device().processor<dsp::Processor>();
        std::array<float, 512> left {}, right {};
        for (int i = 0; i < blocks; ++i)
        {
            for (std::size_t n = 0; n < left.size(); ++n) left[n] = right[n] = amplitude * std::sin (step * (float) (position + (int) n));
            dsp::Block block { .left = left.data(), .right = right.data(), .numSamples = 512, .transport = { .beatsPerMinute = 120.0, .beatPosition = position / 24000.0, .isPlaying = transport.isPlaying() } };
            // A note effect passes the sound by, so it gets a chord that is held from the start.
            if (processor.changesNotes())
            {
                using Type = dsp::NoteEvent::Type;
                const std::array chord { dsp::NoteEvent { .type = Type::on, .noteId = 1, .pitch = 60, .velocity = 0.8f }, dsp::NoteEvent { .type = Type::on, .noteId = 2, .pitch = 64, .velocity = 0.8f } };
                if (i == 0 && transport.isPlaying()) block.events = chord;
                std::array<dsp::NoteEvent, 256> written;
                dsp::NoteOutput output (written);
                processor.processNotes (block, output);
            }
            else processor.process (block);
            position += 512;
            frame->refresh();
            if (afterEach) afterEach();
        }
    }

    std::unique_ptr<ui::DeviceFrame> frame;

private:
    std::unique_ptr<ui::ShownDevice> shown;
    int position = 0;
};

struct PlacedControl { std::string id; juce::Rectangle<int> area; };

/** The controls that can be seen, in the coordinates of `root`. */
inline void collectControls (juce::Component& root, juce::Component& parent, std::vector<PlacedControl>& placed)
{
    for (auto* child : parent.getChildren())
    {
        if (! child->isVisible()) continue;
        const auto area = root.getLocalArea (child, child->getLocalBounds());
        if (auto* control = dynamic_cast<ui::ParameterControl*> (child)) placed.push_back ({ control->id, area });
        else if (dynamic_cast<ui::ReductionDial*> (child) != nullptr)    placed.push_back ({ "the dial", area });
        else if (dynamic_cast<ui::DeviceDisplay*> (child) != nullptr)    placed.push_back ({ "a display", area });
        else if (dynamic_cast<ui::StepRows*> (child) != nullptr)         placed.push_back ({ "the steps", area });
        else if (dynamic_cast<ui::SidechainChoice*> (child) != nullptr)  placed.push_back ({ "sidechain", area });
        else collectControls (root, *child, placed);
    }
}

inline void checkPlaces (juce::Component& root)
{
    std::vector<PlacedControl> placed;
    collectControls (root, root, placed);
    REQUIRE_FALSE (placed.empty());
    for (std::size_t i = 0; i < placed.size(); ++i)
    {
        INFO (placed[i].id << " at " << placed[i].area.toString());
        CHECK_FALSE (placed[i].area.isEmpty());
        CHECK (root.getLocalBounds().contains (placed[i].area));
        for (std::size_t k = i + 1; k < placed.size(); ++k)
        {
            // A control may stand on a drawing, if it does so completely.
            const auto isDrawing = [] (const PlacedControl& p) { return p.id == "the dial" || p.id == "a display"; };
            if (isDrawing (placed[i]) != isDrawing (placed[k]) && (placed[i].area.contains (placed[k].area) || placed[k].area.contains (placed[i].area))) continue;
            INFO ("and " << placed[k].id << " at " << placed[k].area.toString());
            CHECK_FALSE (placed[i].area.intersects (placed[k].area));
        }
    }
}
}
