#include "MixerStrip.h"
#include "commands/SendCommands.h"
#include "commands/TrackCommands.h"
#include "ui/devices/DeviceActions.h"

/** Sends and output of a strip. A row stands for the same receiving track in every strip. */
namespace daw::ui
{
const SendItem* MixerStrip::sendTo (int receiver) const
{
    if (const auto* t = workspace.scene.track (channel))
        for (auto& s : t->sends) if (s.to == receiver) return &s;
    return nullptr;
}

int MixerStrip::receiverAt (int row) const
{
    const auto& list = workspace.scene.receivers();
    return row >= 0 && row < (int) list.size() ? list[(std::size_t) row] : 0;
}

double MixerStrip::sendLevelAt (int row) const
{
    const auto* send = sendTo (receiverAt (row));
    return send != nullptr ? send->level : -100.0;
}

void MixerStrip::scrollSends (int by)
{
    const int last = juce::jmax (0, (int) workspace.scene.receivers().size() + 1 - StripLayout::visibleSends);
    const int next = juce::jlimit (0, last, firstSend + by);
    if (std::exchange (firstSend, next) != next) repaint();
}

void MixerStrip::dragSend (const juce::MouseEvent& e)
{
    if (! isDraggingSend)
    {
        if (! isRealDrag (e)) return;
        isDraggingSend = true;
        group.beginChange ("Send level");
    }

    e.source.enableUnboundedMouseMovement (true);
    const auto width = (double) juce::jmax (60, layout().sends.getWidth());
    group.setSend (channel, receiverAt (pressed.slot), LevelScale::decibelsAt (sendDrag.move ((e.position.x - e.mouseDownPosition.x) / width, e.mods.isShiftDown())));
}

//==============================================================================
void MixerStrip::showSendMenu (int receiver)
{
    const auto* send = sendTo (receiver);
    juce::PopupMenu menu;

    if (send != nullptr)
    {
        const auto ref = deviceRef (send->number);
        menu.addItem ("Before the fader", true, send->isBeforeFader, [this, ref, isBefore = send->isBeforeFader] { workspace.setProperty (ref, "pre", isBefore ? "off" : "on"); });
        menu.addItem (send->isActive ? "Turn off" : "Turn on", [this, ref, isActive = send->isActive] { workspace.setProperty (ref, "active", isActive ? "off" : "on"); });
        menu.addItem ("Delete send", [this, number = send->number] { deleteDevice (workspace, number); });
        menu.addSeparator();
    }

    if (const auto* to = workspace.scene.track (receiver)) menu.addItem ("Go to " + to->name, [this, receiver] { workspace.open ({ .view = View::mixer, .track = receiver }); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24));
}

void MixerStrip::showNewSendMenu()
{
    juce::PopupMenu menu;

    menu.addItem ("New track for effects", [this]
    {
        workspace.run ("Add send", "bus = track.add('Bus')\nsend.add(" + toJuce (trackRef (channel).toString()) + ", to=bus, level=-12dB)");
    });
    menu.addSeparator();

    for (auto& t : workspace.scene.trackList())
    {
        if (t.number == channel || sendTo (t.number) != nullptr) continue;
        menu.addItem (juce::String::repeatedString ("   ", t.depth) + t.name, [this, to = t.number]
        {
            workspace.perform<commands::SendAdd> ({ TrackRef { channel }, TrackRef { to }, -12.0, false });
        });
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24));
}

/** A track plays into its group, so another output means another group. */
void MixerStrip::showOutputMenu()
{
    const auto* t = workspace.scene.track (channel);
    if (t == nullptr) return;

    const auto* top = t;
    while (const auto* parent = workspace.scene.track (top->parent)) top = parent;

    juce::PopupMenu menu;
    menu.addItem ("Master", t->parent != 0, t->parent == 0, [this, after = top->number]
    {
        workspace.perform<commands::TrackMove> ({ { TrackRef { channel } }, TrackRef { after }, {} });
    });

    for (auto& g : workspace.scene.trackList())
    {
        bool isInside = false;
        for (const auto* p = &g; p != nullptr; p = workspace.scene.track (p->parent)) isInside = isInside || p->number == channel;
        if (g.isGroup && ! isInside)
            menu.addItem (juce::String::repeatedString ("   ", g.depth) + g.name, g.number != t->parent, g.number == t->parent, [this, in = g.number]
            {
                workspace.perform<commands::TrackMove> ({ { TrackRef { channel } }, {}, TrackRef { in } });
            });
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (160).withStandardItemHeight (24));
}

//==============================================================================
void MixerStrip::paintSends (juce::Graphics& g, const StripLayout& l)
{
    const int count = (int) workspace.scene.receivers().size(), shown = juce::jlimit (0, StripLayout::visibleSends, count - firstSend);
    if (shown > 0) drawSunk (g, l.send (0).getUnion (l.send (shown - 1)).expanded (0, 1).toFloat(), size::radiusControl);

    for (int row = 0; row < StripLayout::visibleSends; ++row)
    {
        const int index = firstSend + row, to = receiverAt (index);
        const auto box = l.send (row);
        const bool isOver = hovered.slot == index && (hovered.part == Part::send || hovered.part == Part::addSend);

        if (index == count) paintEmpty (g, box, isOver);
        if (index >= count) return;

        const auto letter = index < 26 ? juce::String::charToString ((juce::juce_wchar) ('A' + index)) : juce::String (index + 1);
        const auto* target = workspace.scene.track (to);
        const auto text = box.reduced (5, 0);

        if (to == channel)
        {
            g.setColour (color::text2);
            drawText (g, widthMode == StripWidth::narrow ? letter : letter + " in", TextStyle::small, text);
            continue;
        }

        const auto* send = sendTo (to);
        const bool isOn = send != nullptr && send->isActive;
        const auto cell = box.reduced (1, 0).toFloat();
        if (send == nullptr && isOver) fillRounded (g, cell, color::wellHover, size::radiusItem);
        if (send != nullptr) drawValue (g, cell, std::round ((float) LevelScale::fractionOf (send->level) * cell.getWidth()), ! isOn ? color::valueOff : isOver ? color::valueHover : color::value, size::radiusItem);

        g.setColour (isOn ? color::text : isOver ? color::text2 : color::textOff);
        const bool isWide = widthMode == StripWidth::wide && target != nullptr;
        const auto value = send == nullptr ? juce::String ("off") : juce::String (juce::roundToInt (send->level)).replace ("-", juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")));
        const auto name = isWide ? target->name : letter;
        const auto namePlace = isWide ? text.withTrimmedRight (26) : text;
        drawText (g, name, TextStyle::small, namePlace);
        if (widthMode != StripWidth::narrow) drawText (g, send != nullptr && send->level <= -99.5 ? decibelText (-100.0) : value, TextStyle::small, text, juce::Justification::centredRight);

        // Before the fader: a dot after the name.
        if (send != nullptr && send->isBeforeFader)
            drawDot (g, { (float) namePlace.getX() + juce::jmin (textWidth (name, TextStyle::small), (float) namePlace.getWidth()) + 5.0f, cell.getCentreY() }, 4.0f, isOn ? color::on : color::textOff);
    }
}
}
