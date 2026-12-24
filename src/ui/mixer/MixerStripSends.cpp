#include "MixerStrip.h"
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

int MixerStrip::sendsIn() const
{
    int count = 0;
    for (auto& t : workspace.scene.trackList()) for (auto& send : t.sends) if (send.to == channel) ++count;
    return count;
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
        // For the same send of every selected track.
        const auto forAll = [this, receiver] (const juce::String& label, const juce::String& before, const juce::String& after)
        {
            juce::String script;
            for (int n : group.tracksWith (channel))
                if (const auto* t = workspace.scene.track (n))
                    for (auto& s : t->sends) if (s.to == receiver) script << before << toJuce (deviceRef (s.number).toString()) << after << "\n";
            workspace.run (label, script);
        };

        menu.addItem ("Before the fader", true, send->isBeforeFader, [forAll, isBefore = send->isBeforeFader] { forAll (isBefore ? "Send after the fader" : "Send before the fader", {}, isBefore ? ".pre = off" : ".pre = on"); });
        menu.addItem (send->isActive ? "Turn off" : "Turn on", [forAll, isActive = send->isActive] { forAll (isActive ? "Turn send off" : "Turn send on", {}, isActive ? ".active = off" : ".active = on"); });
        menu.addItem ("Delete send", [forAll] { forAll ("Delete send", "device.delete([", "])"); });
        menu.addSeparator();
    }

    const bool isOnFaders = group.sendOnFaders() == receiver;
    menu.addItem (isOnFaders ? "Show levels on the faders" : "Show these sends on the faders", [this, receiver, isOnFaders] { group.setSendOnFaders (isOnFaders ? 0 : receiver); });
    if (const auto* to = workspace.scene.track (receiver)) menu.addItem ("Go to " + to->name, [this, receiver] { workspace.open ({ .view = View::mixer, .track = receiver }); });
    menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this).withMousePosition().withMinimumWidth (180).withStandardItemHeight (24));
}

juce::String MixerStrip::returnScript (const std::vector<int>& from, const juce::String& name, const juce::String& device)
{
    juce::String script = "bus = track.add('" + name + "')\n";
    if (device.isNotEmpty()) script << "effect = device.add(bus, '" << device << "')\neffect.mix = 100%\n";
    for (int n : from) script << "send.add(" << toJuce (trackRef (n).toString()) << ", to=bus, level=-12dB)\n";
    return script;
}

void MixerStrip::showNewSendMenu()
{
    juce::PopupMenu menu, others;
    const auto from = group.tracksWith (channel);
    const auto& returns = workspace.scene.receivers();
    const auto isReturn = [&] (int number) { return std::find (returns.begin(), returns.end(), number) != returns.end(); };
    const auto add = [&] (juce::PopupMenu& to, const juce::String& name, int number)
    {
        to.addItem (name, [this, number]
        {
            group.beginChange ("Add send");
            group.setSend (channel, number, -12.0);
            group.endChange (true);
        });
    };

    // The returns that are there come first. Any other track can receive as well, but that is rarely meant.
    bool hasReturns = false;
    for (auto& t : workspace.scene.trackList())
    {
        if (std::find (from.begin(), from.end(), t.number) != from.end() || sendTo (t.number) != nullptr) continue;
        if (! isReturn (t.number)) { add (others, juce::String::repeatedString ("   ", t.depth) + t.name, t.number); continue; }
        if (! std::exchange (hasReturns, true)) menu.addSectionHeader ("Send to");
        add (menu, t.name, t.number);
    }

    menu.addSectionHeader ("New return");
    struct Kind { const char* label; const char* name; const char* device; };
    for (auto& k : { Kind { "Reverb", "Reverb", "reverb" }, Kind { "Delay", "Delay", "delay" }, Kind { "Empty", "Bus", "" } })
        menu.addItem (k.label, [this, k] { workspace.run ("Add return", returnScript (group.tracksWith (channel), k.name, k.device)); });

    if (others.getNumItems() > 0)
    {
        menu.addSeparator();
        menu.addSubMenu ("Send to another track", others);
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this).withMousePosition().withMinimumWidth (180).withStandardItemHeight (24));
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

    menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this).withMousePosition().withMinimumWidth (160).withStandardItemHeight (24));
}

//==============================================================================
void MixerStrip::paintSends (juce::Graphics& g, const StripLayout& l)
{
    paintEmpty (g, l.addSend, hovered.part == Part::addSend);
    const int count = (int) workspace.scene.receivers().size(), first = group.firstSend(), shown = juce::jlimit (0, l.visibleSends, count - first);
    if (shown > 0) drawSunk (g, l.send (0).getUnion (l.send (shown - 1)).expanded (0, 1).toFloat(), size::radiusControl);
    paintScrollMarks (g, l.sends, first > 0, first + shown < count);

    for (int row = 0; row < shown; ++row)
    {
        const int index = first + row, to = receiverAt (index);
        const auto box = l.send (row);
        const bool isOver = hovered.slot == index && hovered.part == Part::send;
        const auto letter = index < 26 ? juce::String::charToString ((juce::juce_wchar) ('A' + index)) : juce::String (index + 1);
        const auto* target = workspace.scene.track (to);
        const auto text = box.reduced (5, 0);

        if (to == channel)
        {
            g.setColour (color::text2);
            drawText (g, isNarrow() ? letter : letter + "  " + juce::String (sendsIn()) + " in", TextStyle::small, text);
            continue;
        }

        const auto* send = sendTo (to);
        const bool isOn = send != nullptr && send->isActive;
        const auto cell = box.reduced (1, 0).toFloat();
        if (send == nullptr && isOver) fillRounded (g, cell, color::wellHover, size::radiusItem);
        if (send != nullptr) drawValue (g, cell, std::round ((float) LevelScale::fractionOf (send->level) * cell.getWidth()), ! isOn || target == nullptr ? color::valueOff : target->color.withAlpha (isOver ? 0.65f : 0.45f), size::radiusItem);

        g.setColour (isOn ? color::text : isOver ? color::text2 : color::textOff);
        const bool isWide = widthMode() == StripWidth::wide && target != nullptr;
        const auto value = send == nullptr ? juce::String ("off") : juce::String (juce::roundToInt (send->level)).replace ("-", juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")));
        const auto name = isWide ? target->name : letter;
        const auto namePlace = isWide ? text.withTrimmedRight (26) : text;
        drawText (g, name, TextStyle::small, namePlace);
        if (! isNarrow()) drawText (g, send != nullptr && send->level <= -99.5 ? decibelText (-100.0) : value, TextStyle::small, text, juce::Justification::centredRight);

        // Before the fader: a dot after the name.
        if (send != nullptr && send->isBeforeFader)
            drawDot (g, { (float) namePlace.getX() + juce::jmin (textWidth (name, TextStyle::small), (float) namePlace.getWidth()) + 5.0f, cell.getCentreY() }, 4.0f, isOn ? color::on : color::textOff);
    }
}
}
