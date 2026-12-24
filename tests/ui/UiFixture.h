#pragma once

#include "ai/Proposals.h"
#include "devices/Catalog.h"
#include "engine/EngineHost.h"
#include "ui/devices/DevicesView.h"
#include "ui/mixer/MixerView.h"
#include "ui/notes/NotesView.h"
#include "ui/shell/MainView.h"
#include "ui/steps/StepsView.h"
#include "ui/theme/LookAndFeel.h"

namespace daw::test
{
/** The whole interface on a project, without a window on the screen. Mouse events are given
    to components directly and frames are run by hand. Nothing glides, unless a test asks for it. */
struct UiFixture
{
    explicit UiFixture (const std::string& script = {})
        : engine (createEngine ("AINativeDAW-tests")), session (createProject (*engine)), transport (session.project())
    {
        juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
        ui::motion::isReduced = true;
        if (! script.empty())
            if (const auto done = session.run (script, {}); ! done) problem = done.error().message;
        ui::MainView::Host host;
        host.proposals = &proposals;
        view = std::make_unique<ui::MainView> (session, transport, std::move (host));
    }

    ~UiFixture()
    {
        view.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    /** Undo writes values that nobody has set as what they are anyway, so those are left out. */
    static void dropUsualValues (juce::ValueTree tree)
    {
        if (tree.hasType ("DAW_VALUES"))
            if (const auto* type = devices::findType (tree.getParent()[ids::deviceType].toString().toStdString()))
                for (const auto device = type->create(); auto& p : device->parameters())
                    if (const juce::Identifier id (juce::String (p.id.data(), p.id.size())); tree.hasProperty (id) && juce::approximatelyEqual ((float) tree[id], (float) p.defaultValue)) tree.removeProperty (id, nullptr);
        for (auto child : tree) dropUsualValues (child);
    }

    /** What the project is made of, without how it was played last and which numbers were given out. */
    std::string content()
    {
        auto state = session.project().edit().state.createCopy();
        state.removeChild (state.getChildWithName (te::IDs::TRANSPORT), nullptr);
        state.removeChild (state.getChildWithName (ids::project), nullptr);
        for (auto& id : { te::IDs::lastSignificantChange, te::IDs::projectID, te::IDs::creationTime }) state.removeProperty (id, nullptr);
        dropUsualValues (state);
        return state.toXmlString().toStdString();
    }

    /** An event as the component would get it from the screen. */
    static juce::MouseEvent event (juce::Component& c, juce::Point<int> at, juce::Point<int> downAt, int modifiers = juce::ModifierKeys::leftButtonModifier, int clicks = 1)
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), juce::ModifierKeys (modifiers), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                 &c, &c, now, downAt.toFloat(), now, clicks, at != downAt };
    }

    /** The left button with the key that leaves the grid and changes velocities: Cmd on a Mac, where Alt copies. */
   #if JUCE_MAC
    static constexpr int leavesGrid = juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::commandModifier;
   #else
    static constexpr int leavesGrid = juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier;
   #endif

    /** One refresh of the screen. */
    static void frame (double length = 1.0 / 60.0)
    {
        static double now = 1000.0;
        juce::SharedResourcePointer<ui::FrameClock> clock;
        clock->tick (now += length);
    }

    static void click (juce::Component& c, juce::Point<int> at, int modifiers = juce::ModifierKeys::leftButtonModifier)
    {
        c.mouseDown (event (c, at, at, modifiers));
        c.mouseUp (event (c, at, at, modifiers));
    }

    /** Unless it is released, what it has come to is shown by the next frame, which is run here. */
    static void drag (juce::Component& c, juce::Point<int> from, juce::Point<int> to, int modifiers = juce::ModifierKeys::leftButtonModifier, bool shouldRelease = true)
    {
        c.mouseDown (event (c, from, from, modifiers));
        for (int i = 1; i <= 8; ++i) c.mouseDrag (event (c, from + (to - from) * i / 8, from, modifiers));
        if (shouldRelease) c.mouseUp (event (c, to, from, modifiers)); else frame();
    }

    /** The first component of a type inside another. */
    template <class Type>
    static Type* find (juce::Component& parent)
    {
        for (auto* child : parent.getChildren())
        {
            if (auto* found = dynamic_cast<Type*> (child)) return found;
            if (auto* found = find<Type> (*child)) return found;
        }

        return nullptr;
    }

    ui::LookAndFeel lookAndFeel;
    std::unique_ptr<te::Engine> engine;
    commands::Session session;
    ai::Proposals proposals { session };
    Transport transport;
    std::unique_ptr<ui::MainView> view;
    std::string problem;
};
}
