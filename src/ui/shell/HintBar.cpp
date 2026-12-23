#include "HintBar.h"

namespace daw::ui
{
HintBar::HintBar (juce::Component& w) : window (w)
{
    setOpaque (true);
    window.addMouseListener (&watcher, true);
}

HintBar::~HintBar()     { window.removeMouseListener (&watcher); }

void HintBar::setStatus (const Status& s)
{
    const auto device = s.sampleRate <= 0 ? juce::String ("No audio device")
                                          : juce::String (s.sampleRate / 1000.0, s.sampleRate == std::floor (s.sampleRate / 1000.0) * 1000.0 ? 0 : 1) + " kHz    "
                                              + juce::String (s.blockSize) + " smp  " + juce::String (s.latencyMs, 1) + " ms";
    const auto dsp = s.sampleRate <= 0 ? juce::String() : "DSP " + juce::String (juce::roundToInt (s.load * 100.0)) + "%";
    if (device == status && dsp == load) return;
    status = device;
    load = dsp;
    isLoadHigh = s.load >= 0.7;
    repaint (statusArea());
}

void HintBar::say (juce::String m, bool problem)
{
    message = std::move (m);
    messageTime = juce::Time::getMillisecondCounter();
    isProblem = problem;
    repaint();
}

void HintBar::refresh()
{
    if (! window.isShowing()) return;
    const auto position = window.getMouseXYRelative();
    if (! window.getLocalBounds().contains (position)) return;

    const auto mods = juce::ModifierKeys::getCurrentModifiers();
    for (auto* c = window.getComponentAt (position); c != nullptr; c = c->getParentComponent())
        if (auto* source = dynamic_cast<HintSource*> (c))
            return show (source->hintAt (c->getLocalPoint (&window, position), mods));
}

void HintBar::show (Hint h)
{
    const auto same = [&]
    {
        return h.subject == hint.subject && std::equal (h.actions.begin(), h.actions.end(), hint.actions.begin(), hint.actions.end(),
                                                        [] (auto& a, auto& b) { return a.keys == b.keys && a.verb == b.verb; });
    };

    if (same()) return;
    if (juce::Time::getMillisecondCounter() - messageTime > 3000) message.clear();
    hint = std::move (h);
    repaint (getLocalBounds().withTrimmedRight (statusArea().getWidth()));
}

// While a drag goes on, the component that began it speaks, wherever the pointer is.
void HintBar::showDrag (const juce::MouseEvent& e)
{
    for (auto* c = e.originalComponent; c != nullptr; c = c->getParentComponent())
        if (auto* source = dynamic_cast<HintSource*> (c))
            return show (source->hintAt (c->getLocalPoint (e.originalComponent, e.getPosition()), e.mods));
}

void HintBar::mouseUp (const juce::MouseEvent& e)
{
    if (statusArea().contains (e.getPosition()) && onStatusClicked) onStatusClicked();
}

void HintBar::paint (juce::Graphics& g)
{
    g.fillAll (colour::panel);
    auto area = getLocalBounds().reduced (size::inset, 0);
    auto right = statusArea().withTrimmedRight (size::inset);

    if (load.isNotEmpty())
    {
        g.setColour (isLoadHigh ? colour::mute : colour::text2);
        drawText (g, load, TextStyle::body, right.removeFromRight (50), juce::Justification::centredRight);
    }

    g.setColour (colour::text2);
    drawText (g, status, TextStyle::body, right, juce::Justification::centredRight);
    area.setRight (statusArea().getX() - size::gap);

    if (message.isNotEmpty())
    {
        g.setColour (isProblem ? colour::mute : colour::text);
        drawText (g, message, TextStyle::body, area);
        return;
    }

    g.setColour (colour::text);
    drawText (g, hint.subject, TextStyle::body, area);
    area.removeFromLeft (juce::roundToInt (textWidth (hint.subject, TextStyle::body)) + 14);

    for (auto& a : hint.actions)
    {
        const int keys = juce::roundToInt (textWidth (a.keys, TextStyle::small)) + 8, verb = juce::roundToInt (textWidth (a.verb, TextStyle::body));
        if (area.getWidth() < keys + 4 + verb) break;
        const auto key = area.removeFromLeft (keys).withSizeKeepingCentre (keys, 15);
        g.setColour (colour::control);
        g.fillRoundedRectangle (key.toFloat(), size::radiusItem);
        g.setColour (colour::text);
        drawText (g, a.keys, TextStyle::small, key, juce::Justification::centred);
        area.removeFromLeft (4);
        g.setColour (colour::text2);
        drawText (g, a.verb, TextStyle::body, area.removeFromLeft (verb + 1));
        area.removeFromLeft (14);
    }
}
}
