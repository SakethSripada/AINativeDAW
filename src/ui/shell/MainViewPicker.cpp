#include "MainView.h"
#include "ui/library/Picker.h"

/** The picker, which lies over the views, and what is dragged out of it or dropped. */
namespace daw::ui
{
void MainView::pick (const PickerRequest& request)
{
    if (! app.browser || (request.what == PickerRequest::What::effect && request.track == 0))
    {
        if (request.onClosed) request.onClosed();
        return;
    }

    closePicker();
    pickerClosed = request.onClosed;
    openPicker = std::make_unique<Picker> (workspace, *app.browser, request);
    openPicker->onClose = [this] { closePicker(); };
    addAndMakeVisible (*openPicker);
    openPicker->setBounds (getLocalBounds());

    // The names of the tracks stay in sight, so that one sees what is there already and where the new one comes.
    const auto song = getLocalArea (arrangement, arrangement->getLocalBounds());
    const bool isSongShown = allViews.isInFront (View::song);
    const auto from = request.from.isEmpty() ? (isSongShown ? song : getLocalBounds()).withHeight (0).withWidth (0) : getLocalArea (nullptr, request.from);
    openPicker->placeBeside (from, isSongShown ? song.withWidth (size::trackHeader) : juce::Rectangle<int>());
    if (auto* window = getTopLevelComponent(); window->isOnDesktop()) window->toFront (true);       // a device's window may have asked
    openPicker->takeKeyboard();
}

/** What closes it may be a click in it, so it goes away a moment later. */
void MainView::closePicker()
{
    if (openPicker == nullptr) return;
    openPicker->setVisible (false);
    if (const auto tell = std::exchange (pickerClosed, nullptr)) tell();
    closedPicker = std::move (openPicker);
    juce::MessageManager::callAsync ([safe = SafePointer (this)] { if (safe != nullptr) safe->closedPicker.reset(); });
    takeFocus();
}

/** What is dragged from the picker goes to what lies under it. */
void MainView::dragOperationStarted (const SourceDetails&)     { if (openPicker != nullptr) openPicker->setAside (true); }
void MainView::dragOperationEnded (const SourceDetails&)       { if (openPicker != nullptr) openPicker->setAside (false); }

void MainView::placed (const LibraryItems& items)
{
    if (app.browser) for (auto& item : items) app.browser->kept.noteUse (item.id());
    closePicker();
}
}
