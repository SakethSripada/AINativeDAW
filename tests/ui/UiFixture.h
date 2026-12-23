#pragma once

#include "ai/Proposals.h"
#include "engine/EngineHost.h"
#include "ui/shell/MainView.h"
#include "ui/theme/LookAndFeel.h"

namespace daw::test
{
/** The whole interface on a project, without a window on the screen. Mouse events are given
    to components directly and frames are run by hand. */
struct UiFixture
{
    explicit UiFixture (const std::string& script = {})
        : engine (createEngine ("AINativeDAW-tests")), session (createProject (*engine)), transport (session.project())
    {
        juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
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

    /** An event as the component would get it from the screen. */
    static juce::MouseEvent event (juce::Component& c, juce::Point<int> at, juce::Point<int> downAt, int modifiers = juce::ModifierKeys::leftButtonModifier, int clicks = 1)
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), juce::ModifierKeys (modifiers), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                 &c, &c, now, downAt.toFloat(), now, clicks, at != downAt };
    }

    static void click (juce::Component& c, juce::Point<int> at, int modifiers = juce::ModifierKeys::leftButtonModifier)
    {
        c.mouseDown (event (c, at, at, modifiers));
        c.mouseUp (event (c, at, at, modifiers));
    }

    static void drag (juce::Component& c, juce::Point<int> from, juce::Point<int> to, int modifiers = juce::ModifierKeys::leftButtonModifier, bool shouldRelease = true)
    {
        c.mouseDown (event (c, from, from, modifiers));
        for (int i = 1; i <= 8; ++i) c.mouseDrag (event (c, from + (to - from) * i / 8, from, modifiers));
        if (shouldRelease) c.mouseUp (event (c, to, from, modifiers));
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
