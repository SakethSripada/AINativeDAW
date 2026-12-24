#include "MainView.h"
#include "ui/library/Picker.h"

/** Choosing a sound, effect or input, wherever in the program it is asked for. */
namespace daw::ui
{
void MainView::pick (const PickerRequest& request)
{
    if (! app.browser || (request.what == PickerRequest::What::effect && request.track == 0)) return;
    closePicker();
    openPicker = std::make_unique<Picker> (workspace, *app.browser, request);
    openPicker->onClose = [this] { closePicker(); };
    addAndMakeVisible (*openPicker);
    openPicker->setBounds (getLocalBounds());

    // The names of the tracks stay in sight, so that one sees what is there already and where the new one comes.
    const auto names = getLocalArea (arrangement, arrangement->getLocalBounds().withWidth (size::trackHeader));
    const auto from = request.from.isEmpty() ? names.withSize (0, 0) : getLocalArea (nullptr, request.from);
    openPicker->placeBeside (from, allViews.isInFront (View::song) ? names : juce::Rectangle<int>());
    openPicker->takeKeyboard();
}

/** What closes it may be a click in it, so it goes away a moment later. */
void MainView::closePicker()
{
    if (openPicker == nullptr) return;
    openPicker->setVisible (false);
    closedPicker = std::move (openPicker);
    juce::MessageManager::callAsync ([safe = SafePointer (this)] { if (safe != nullptr) safe->closedPicker.reset(); });
    takeFocus();
}

/** What is dragged from the picker goes to what lies under it. */
void MainView::dragOperationStarted (const SourceDetails&)     { if (openPicker != nullptr) openPicker->setAside (true); }
void MainView::dragOperationEnded (const SourceDetails&)       { if (openPicker != nullptr) openPicker->setAside (false); }

void MainView::dropped (const LibraryItems& items)
{
    if (app.browser) for (auto& item : items) app.browser->kept.noteUse (item.id());
    closePicker();
}
}
