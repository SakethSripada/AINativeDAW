#include "ModulationPane.h"

namespace daw::ui
{
ModulationPane::ModulationPane (Workspace& w, juce::Component& r) : workspace (w), root (r), soundPanel (w)
{
    setInterceptsMouseClicks (false, true);
    addAndMakeVisible (soundPanel);
    root.addChildComponent (overlay);
    soundPanel.onChoose = [this] (int m) { choose (m); };
    soundPanel.onDrag = [this] (int m, juce::Point<int> at) { drag (m, at); };
    soundPanel.onDrop = [this] { drop(); };
}

void ModulationPane::show (int newChannel)
{
    const bool isOther = std::exchange (channel, newChannel) != newChannel;
    if (editor != nullptr && (isOther || findModulator (workspace, editor->number) == nullptr)) choose (0);
    soundPanel.show (channel);
    if (editor != nullptr) editor->update();
}

void ModulationPane::refresh()
{
    soundPanel.refresh();
    if (editor != nullptr) editor->refresh();
}

void ModulationPane::choose (int modulator)
{
    if ((editor != nullptr ? editor->number : 0) == modulator) return;
    editor.reset();

    if (modulator != 0 && findModulator (workspace, modulator) != nullptr)
    {
        editor = std::make_unique<ModulatorPanel> (workspace, modulator);

        // Later, because this deletes the button that was pressed.
        editor->onClose = [safe = SafePointer (this)] { juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->choose (0); }); };
        editor->onDrag = [this, modulator] (juce::Point<int> at) { drag (modulator, at); };
        editor->onDrop = [this] { drop(); };
        addAndMakeVisible (*editor);
    }

    soundPanel.setChosen (editor != nullptr ? modulator : 0);
    if (onWidthChanged) onWidthChanged();
    resized();                              // the width may have stayed the same
    refresh();
}

int ModulationPane::widthFor (int available)
{
    int width = soundPanel.idealWidth();
    if (editor == nullptr) return width;

    // The devices keep at least a good part of the room, because they are what the source is dragged onto.
    const bool isNarrow = width + editor->idealWidth (false) > available * 55 / 100;
    editor->setNarrow (isNarrow);
    return width + size::relatedGap + editor->idealWidth (isNarrow);
}

void ModulationPane::resized()
{
    auto area = getLocalBounds();
    soundPanel.setBounds (area.removeFromLeft (soundPanel.idealWidth()));
    area.removeFromLeft (size::relatedGap);
    if (editor != nullptr) editor->setBounds (area);
}

//==============================================================================
void ModulationPane::drag (int modulator, juce::Point<int> screenPosition)
{
    const auto* m = findModulator (workspace, modulator);
    if (m == nullptr) return;
    dragged = modulator;
    if (onDragMoved) onDragMoved (screenPosition);

    auto targets = targetsIn (root);
    std::erase_if (targets, [&] (auto& t) { return t.key.ref == modulatorRef (modulator); });

    overlay.setBounds (root.getLocalBounds());
    overlay.show (std::move (targets), root.getLocalPoint (nullptr, screenPosition), m->getName(), colourOf (*m), [&] (const AutomationKey& key)
    {
        return automationName (workspace.session.project(), key) + " " + amountText (firstAmount (workspace, *m, key), 0);
    });
}

void ModulationPane::drop()
{
    const int modulator = std::exchange (dragged, 0);
    const auto target = overlay.target();
    overlay.finish();
    if (modulator != 0 && target) routeTo (workspace, modulator, *target);
}

bool ModulationPane::cancelDrag()
{
    if (const int modulator = std::exchange (dragged, 0); modulator != 0)
    {
        if (auto* chip = soundPanel.chip (modulator)) chip->cancelDrag();
        if (editor != nullptr) editor->cancelDrag();
        overlay.finish();
        return true;
    }

    return editor != nullptr && editor->cancelDrag();
}

bool ModulationPane::stepBack()
{
    if (cancelDrag()) return true;
    if (editor == nullptr) return false;
    choose (0);
    return true;
}
}
