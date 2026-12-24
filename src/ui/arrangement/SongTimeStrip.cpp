#include "SongTimeStrip.h"
#include "commands/SongCommands.h"
#include "ui/support/Prompt.h"
#include "ui/support/TimeText.h"
#include "ui/support/timeline/OwnDrag.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
namespace
{
juce::String exact (double bpm)             { return toJuce (commands::printNumber (bpm)); }
juce::String tempoText (double bpm)         { return exact (std::round (bpm * 100.0) / 100.0); }
}

SongTimeStrip::SongTimeStrip (Workspace& w, const ArrangementState& s, Timeline& t) : workspace (w), state (s), timeline (t)
{
    setOpaque (true);
    setTitle ("Tempo and time signature");
}

bool SongTimeStrip::isNeeded() const        { return workspace.scene.tempos().size() > 1 || workspace.scene.bars().changes().size() > 1; }

const std::vector<daw::songtime::TempoChange>& SongTimeStrip::tempos() const       { return dragged.empty() ? workspace.scene.tempos() : dragged; }
juce::String SongTimeStrip::position (Ticks t) const       { return toJuce (notation::printPosition (workspace.scene.bars().toPosition (t))); }

/** Meters stand behind a tempo at the same place. A mark that others leave no room for is left out,
    until the view is closer; the one in the hand never is. */
std::vector<SongTimeStrip::Mark> SongTimeStrip::marks() const
{
    std::vector<Mark> result;
    const auto add = [&] (Mark m)
    {
        int x = juce::roundToInt (state.axis.toX (m.at)) + 1;
        if (m.isMeter)
            for (auto& other : result) if (! other.isMeter && other.at == m.at) x = other.area.getRight() + 2;
        m.area = { x, 3, (int) std::ceil (textWidth (m.text, TextStyle::smallStrong)) + 10, height - 4 };
        result.push_back (std::move (m));
    };

    const auto isHeld = [&] (const Mark& m) { return pressed && pressed->isMeter == m.isMeter && pressed->index == m.index; };

    for (std::size_t i = 0; i < tempos().size(); ++i)
        add ({ false, i, tempos()[i].at, tempoText (tempos()[i].bpm), {} });

    const auto& meters = workspace.scene.bars().changes();
    for (std::size_t i = 0; i < meters.size(); ++i)
        add ({ true, i, pressed && pressed->isMeter && pressed->index == i && way != Way::none ? meterDrop : meters[i].start, toJuce (meters[i].meter.toString()), {} });

    // From the left, because the first of a crowd says what the song is at when it gets there.
    std::ranges::stable_sort (result, {}, [] (const Mark& m) { return m.area.getX(); });
    std::vector<Mark> shown;

    for (auto& m : result)
    {
        const auto isInTheWay = [&] (const Mark& other) { return other.area.intersects (m.area); };
        if (isHeld (m)) std::erase_if (shown, isInTheWay);
        else if (std::ranges::any_of (shown, isInTheWay)) continue;
        shown.push_back (m);
    }

    return shown;
}

std::optional<SongTimeStrip::Mark> SongTimeStrip::markAt (juce::Point<int> p) const
{
    const auto all = marks();
    const auto found = std::find_if (all.rbegin(), all.rend(), [&] (auto& m) { return p.x >= m.area.getX() - 1 && p.x < m.area.getRight(); });
    return found != all.rend() ? std::optional (*found) : std::nullopt;
}

//==============================================================================
void SongTimeStrip::paint (juce::Graphics& g)
{
    g.fillAll (colour::recess);
    const auto [low, high] = std::minmax_element (tempos().begin(), tempos().end(), [] (auto& a, auto& b) { return a.bpm < b.bpm; });
    const auto yOf = [&, least = low->bpm, most = high->bpm] (double bpm) { return most > least ? juce::jmap ((float) bpm, (float) least, (float) most, (float) height - 3.5f, 4.5f) : (float) height - 3.5f; };
    const auto right = (float) getWidth();

    juce::Path line;
    for (std::size_t i = 0; i < tempos().size(); ++i)
    {
        const auto& t = tempos()[i];
        const bool isLast = i + 1 == tempos().size();
        const auto x = (float) juce::jlimit (-1.0e6, 1.0e6, state.axis.toX (t.at)), end = isLast ? right : (float) juce::jlimit (-1.0e6, 1.0e6, state.axis.toX (tempos()[i + 1].at));
        if (i == 0) line.startNewSubPath (x, yOf (t.bpm)); else line.lineTo (x, yOf (t.bpm));
        line.lineTo (juce::jmax (x, end), yOf (t.glides ? tempos()[i + 1].bpm : t.bpm));
    }

    g.setColour (colour::thumb);
    g.strokePath (line, juce::PathStrokeType (1.5f));

    for (auto& m : marks())
    {
        if (! m.area.intersects (g.getClipBounds())) continue;
        fillRounded (g, m.area.toFloat(), m.isMeter ? colour::raised : colour::section, size::radiusItem);
        g.setColour (colour::text);
        drawText (g, m.text, TextStyle::smallStrong, m.area, juce::Justification::centred);
    }
}

//==============================================================================
void SongTimeStrip::mouseDown (const juce::MouseEvent& e)
{
    pressed = markAt (e.getPosition());
    way = Way::none;
    if (! pressed) return;
    if (e.mods.isPopupMenu()) return showMenu (*pressed);

    grabbedAt = state.axis.toTicks (e.position.x);
    timeline.press (std::make_unique<OwnDrag> (OwnDrag::Parts { [this] (const juce::MouseEvent& at) { dragTo (at); }, [this] { release(); }, [this] { endDrag(); },
                                                                    [this] { return way == Way::sideways ? CanvasDrag::Edges::sideways : CanvasDrag::Edges::none; } }), e);
}

void SongTimeStrip::mouseDrag (const juce::MouseEvent& e)     { timeline.drag (e); }
void SongTimeStrip::mouseUp (const juce::MouseEvent& e)       { timeline.release (e); }

void SongTimeStrip::dragTo (const juce::MouseEvent& e)
{
    if (! pressed || (way == Way::none && ! isRealDrag (e))) return;
    const auto& scene = workspace.scene;

    if (way == Way::none)
    {
        const bool isUpright = ! pressed->isMeter && std::abs (e.getDistanceFromDragStartY()) > std::abs (e.getDistanceFromDragStartX());
        if (! isUpright && pressed->index == 0) return;         // the song starts with it
        way = isUpright ? Way::upright : Way::sideways;
    }

    const auto wanted = std::max<Ticks> (0, pressed->at + state.axis.toTicks (e.position.x) - grabbedAt);

    if (pressed->isMeter)
    {
        meterDrop = std::max<Ticks> (scene.bar(), scene.bars().snap (wanted, scene.bar()));
    }
    else
    {
        dragged = scene.tempos();
        auto& mark = dragged[pressed->index];

        if (way == Way::upright)
        {
            const double perPixel = e.mods.isShiftDown() ? 0.1 : 1.0;
            mark.bpm = juce::jlimit (te::TempoSetting::minBPM, te::TempoSetting::maxBPM, std::round ((mark.bpm - e.getDistanceFromDragStartY() * perPixel) / perPixel) * perPixel);
        }
        else
        {
            // Between its neighbours, so that a glide never turns around.
            const auto first = dragged[pressed->index - 1].at + 1, last = pressed->index + 1 < dragged.size() ? dragged[pressed->index + 1].at - 1 : std::numeric_limits<Ticks>::max();
            mark.at = juce::jlimit (first, last, scene.bars().snap (wanted, e.mods.isAltDown() ? 0 : state.step (workspace.scene.bar())));
        }
    }

    repaint();
}

void SongTimeStrip::release()
{
    const auto mark = pressed;
    const auto finished = way;
    const auto wanted = dragged;
    endDrag();
    if (! mark || finished == Way::none) return;

    if (mark->isMeter)
    {
        const auto& map = workspace.scene.bars();
        const auto& change = map.changes()[mark->index];
        if (meterDrop == change.start) return;
        const auto bar = juce::String (map.barAt (meterDrop));
        workspace.run ("Move time signature", "meter.clear(bars=" + juce::String (change.bar) + ")\nmeter.set(at=" + bar + ", meter='" + mark->text + "')");
        return;
    }

    if (wanted == workspace.scene.tempos()) return;

    // Written out from the start, because moving one changes the ways to it and from it.
    juce::String script ("tempo.clear()\nsong.tempo = " + exact (wanted.front().bpm) + "\n");
    for (std::size_t i = 0; i < wanted.size(); ++i)
    {
        if (i > 0 && ! wanted[i - 1].glides) script << "tempo.set(at=" << position (wanted[i].at) << ", bpm=" << exact (wanted[i].bpm) << ")\n";
        if (wanted[i].glides) script << "tempo.set(at=" << position (wanted[i].at) << ", bpm=" << exact (wanted[i + 1].bpm)
                                     << ", over=" << toJuce (notation::printTicks (wanted[i + 1].at - wanted[i].at)) << ")\n";
    }

    workspace.run (finished == Way::upright ? "Change tempo" : "Move tempo change", script);
}

void SongTimeStrip::endDrag()
{
    pressed.reset();
    dragged.clear();
    if (std::exchange (way, Way::none) != Way::none) repaint();
}

void SongTimeStrip::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const auto m = markAt (e.getPosition()); ! m)   addTempo (state.axis.toTicks (e.x));
    else if (m->isMeter)                                askForMeter (workspace.scene.bars().changes()[m->index].bar, m->text);
    else                                                askForTempo (m->at, tempos()[m->index].bpm);
}

void SongTimeStrip::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (markAt (e.getPosition()) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

//==============================================================================
void SongTimeStrip::addTempo (Ticks at)
{
    const auto start = workspace.scene.bars().snapDown (std::max<Ticks> (0, at), state.step (workspace.scene.bar()));
    askForTempo (start, workspace.scene.tempoAt (start));
}

void SongTimeStrip::addMeter (Ticks at)
{
    const auto& bars = workspace.scene.bars();
    const auto start = std::max<Ticks> (0, at);
    askForMeter (bars.barAt (start), toJuce (bars.at (start).meter.toString()));
}

void SongTimeStrip::askForTempo (Ticks at, double current)
{
    askForText (*getParentComponent(), "Tempo from bar " + barText (workspace.scene, at), tempoText (current), [this, at] (juce::String text)
    {
        // A tempo that others glide to or from keeps those ways.
        const auto& all = workspace.scene.tempos();
        const auto same = std::find_if (all.begin(), all.end(), [at] (auto& t) { return t.at == at; });
        juce::String script = "tempo.set(at=" + position (at) + ", bpm=" + text.trim() + ")";
        if (same != all.end() && same->glides)
            script << "\ntempo.set(at=" << position (at) << ", bpm=" << exact ((same + 1)->bpm) << ", over=" << toJuce (notation::printTicks ((same + 1)->at - at)) << ")";
        workspace.run ("Change tempo", script);
    });
}

void SongTimeStrip::askForMeter (int bar, const juce::String& current)
{
    askForText (*getParentComponent(), "Time signature from bar " + juce::String (bar), current,
                [this, bar] (juce::String text) { workspace.perform<commands::MeterSet> ({ { bar }, text.trim().toStdString() }); });
}

void SongTimeStrip::showMenu (const Mark& mark)
{
    juce::PopupMenu menu;
    const auto add = [&] (const char* text, Icon icon, std::function<void()> run, bool isEnabled = true)
    {
        juce::PopupMenu::Item row { juce::String (text) };
        row.image = iconDrawable (icon, colour::text2);
        row.isEnabled = isEnabled;
        row.action = std::move (run);
        menu.addItem (std::move (row));
    };

    if (mark.isMeter)
    {
        const int bar = workspace.scene.bars().changes()[mark.index].bar;
        add ("Change", Icon::pencil, [this, bar, text = mark.text] { askForMeter (bar, text); });
        add ("Delete", Icon::bin, [this, bar] { workspace.perform<commands::MeterClear> ({ commands::BarRange { bar, bar + 1 } }); }, mark.index > 0);
    }
    else
    {
        const auto all = tempos();
        const auto now = all[mark.index];
        add ("Change", Icon::pencil, [this, now] { askForTempo (now.at, now.bpm); });

        if (mark.index > 0)
        {
            const auto before = all[mark.index - 1];
            const auto start = "tempo.set(at=" + position (before.at) + ", bpm=";
            if (before.glides) add ("Change at once", Icon::none, [this, start, before] { workspace.run ("Change tempo at once", start + exact (before.bpm) + ")"); });
            else               add ("Glide from the tempo before", Icon::none, [this, start, before, now] { workspace.run ("Glide to tempo", start + exact (now.bpm) + ", over=" + toJuce (notation::printTicks (now.at - before.at)) + ")"); });
        }

        add ("Delete", Icon::bin, [this, now] { workspace.perform<commands::TempoClear> ({ {}, workspace.scene.bars().toPosition (now.at) }); }, mark.index > 0);
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (200).withStandardItemHeight (24));
}

Hint SongTimeStrip::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (way == Way::upright)  return { tempoText (dragged[pressed->index].bpm) + " bpm", { { "Shift", "Finer" }, { "Esc", "Cancel" } } };
    if (way == Way::sideways) return { "To bar " + barText (workspace.scene, pressed->isMeter ? meterDrop : dragged[pressed->index].at), { { "Alt", "Ignore grid" }, { "Esc", "Cancel" } } };

    const auto m = markAt (p);
    if (! m) return { tempoText (workspace.scene.tempoAt (std::max<Ticks> (0, state.axis.toTicks (p.x)))) + " bpm", { { "Double click", "Change the tempo from here" } } };
    if (m->isMeter) return { "Time signature " + m->text, { { "Drag", "Move" }, { "Double click", "Change" } } };
    return { "Tempo " + m->text + " bpm", { { "Drag", "Move" }, { "Drag up or down", "Change" }, { "Double click", "Type" } } };
}
}
