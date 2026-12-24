#include "KeyStrip.h"
#include "commands/TrackSound.h"
#include "library/Catalog.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
namespace
{
const juce::Colour whiteKey { 0xffd9d6ca }, whiteFront { 0xffc5c2b5 }, keyEdge { 0xffa9a698 }, behindBlack { 0xffb7b4a7 };
const Shade blackKey { juce::Colour (0xff3a3d41), juce::Colour (0xff1d1f21) };
constexpr int margin = 5, frontWidth = 4;       // free space beside the keys, and the edge of a white one
}

KeyStrip::KeyStrip (Workspace& w, NotesState& s, Timeline& t) : workspace (w), state (s), timeline (t)
{
    setOpaque (true);
    setTitle ("Keyboard");
    workspace.clock.add (*this);
}

KeyStrip::~KeyStrip()       { workspace.clock.remove (*this); }

void KeyStrip::readNames()
{
    const auto* track = workspace.session.project().track (state.channel);
    const auto sound = track != nullptr ? commands::soundOf (workspace.session.project(), *track) : std::nullopt;
    const auto id = sound && sound->second == "kit" ? sound->id : std::string();
    if (std::exchange (named, id) == id) return;
    names = id.empty() ? std::map<int, std::string>() : library::Catalog::get().keyNames (id);
    repaint();
}

void KeyStrip::paint (juce::Graphics& g)
{
    const auto* t = workspace.scene.track (state.channel);
    const auto lit = t != nullptr ? t->color : color::on;
    const int height = state.rows.height, whiteWidth = getWidth() - margin, blackWidth = getWidth() * 6 / 10;
    const auto visible = g.getClipBounds();
    g.fillAll (color::canvas);
    g.setColour (whiteKey);
    g.fillRect (0, 0, whiteWidth, getHeight());
    g.setColour (whiteFront);
    g.fillRect (whiteWidth - frontWidth, 0, frontWidth, getHeight());

    for (int pitch : state.rows.pitches())
    {
        const juce::Rectangle<int> row (0, state.rows.yOf (pitch) - state.top(), whiteWidth, height);
        if (row.getBottom() < visible.getY() || row.getY() > visible.getBottom()) continue;
        const bool isLit = sounding[(std::size_t) pitch] || pitch == pressed;
        const auto name = names.find (pitch);
        const auto writeName = [&] (juce::Colour c, int width)
        {
            if (name == names.end()) return;
            g.setColour (c);
            drawText (g, toJuce (name->second), TextStyle::small, row.withWidth (width).reduced (3, 0), juce::Justification::centredRight);
        };

        if (juce::MidiMessage::isMidiNoteBlack (pitch))
        {
            // The white keys on both sides meet behind it.
            g.setColour (behindBlack);
            g.fillRect (blackWidth, row.getCentreY(), whiteWidth - blackWidth, 1);
            drawRaised (g, row.withWidth (blackWidth).toFloat(), isLit ? shade::of (lit) : blackKey, size::radiusNote, rightCorners);
            writeName (isLit ? color::ink : color::text, blackWidth);
            continue;
        }

        if (isLit) fillRounded (g, row.toFloat(), lit, size::radiusNote, rightCorners);

        // Only here do two white keys meet without a black one between them.
        if (pitch % 12 == 0 || pitch % 12 == 5)
        {
            g.setColour (keyEdge);
            g.fillRect (row.withTop (row.getBottom() - 1));
        }

        writeName (color::ink, whiteWidth - frontWidth);
        if (pitch % 12 == 0 && name == names.end())
        {
            g.setColour (color::ink);
            drawText (g, pitchName (pitch), TextStyle::smallStrong, row.withTrimmedRight (frontWidth + 2), juce::Justification::centredRight);
        }
    }

    drawCornersOver (g, juce::Rectangle<int> (whiteWidth, getHeight()).toFloat(), size::radiusItem, color::canvas, topRight);
}

void KeyStrip::frame (double)
{
    std::bitset<128> now;

    if (isShowing())
        if (const auto* p = workspace.scene.pattern (workspace.selection.pattern()))
            if (const auto position = workspace.positionInPattern (p->number))
                if (const auto lane = p->notes.find (state.channel); lane != p->notes.end())
                    for (auto& n : lane->second)
                        if (n.start <= *position && *position < n.start + n.length && ! n.mute) now.set ((std::size_t) n.pitch);

    if (now == sounding) return;

    const auto changed = now ^ sounding;
    sounding = now;
    for (int pitch : state.rows.pitches())
        if (changed[(std::size_t) pitch]) repaint (0, state.rows.yOf (pitch) - state.top(), getWidth(), state.rows.height);
}

void KeyStrip::press (int pitch, int velocity)
{
    if (std::exchange (pressed, pitch) == pitch) return;
    if (pitch >= 0) workspace.transport.audition (state.channel, pitch, velocity, Transport::Audition::held);
    else            workspace.transport.endAudition();
    repaint();
}

// Further from the edge is louder, as the front of a key is easier to hit hard.
void KeyStrip::mouseDown (const juce::MouseEvent& e)    { press (state.rows.pitchAt (e.y + state.top()), juce::jlimit (30, 127, 30 + e.x * 97 / getWidth())); }
void KeyStrip::mouseDrag (const juce::MouseEvent& e)    { mouseDown (e); }
void KeyStrip::mouseUp (const juce::MouseEvent&)        { press (-1, 0); }

Hint KeyStrip::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int pitch = state.rows.pitchAt (p.y + state.top());
    const auto name = names.find (pitch);
    return { pitchName (pitch, state.key) + (name != names.end() ? ", " + toJuce (name->second) : juce::String()), { { "Click", "Play" } } };
}
}
