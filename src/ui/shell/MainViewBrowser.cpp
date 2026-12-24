#include "MainView.h"
#include "ui/devices/DeviceActions.h"
#include "ui/library/Adding.h"
#include "ui/library/Picker.h"
#include "ui/library/Placing.h"

/** The library at the side of the window, the picker over it, and dropping things from both and from outside. */
namespace daw::ui
{
namespace
{
constexpr int narrowWindow = 1500;          // the library has to be asked for below this
}

void MainView::addBrowser()
{
    browserView = std::make_unique<LibraryView> (workspace, *host.browser);
    addChildComponent (*browserView);
    addChildComponent (browserEdge);
    workspace.onAudition = [&from = *host.browser] (const presets::Preset* preset)
    {
        if (preset == nullptr) return from.player.stop();
        SoundPlayer::Request request;
        request.maker = SoundPlayer::Request::Maker { commands::PresetSound::sampleRate, commands::auditionSeconds (*preset), [p = *preset] (const SoundPlayer::Request::Add& add)
        {
            return commands::auditionPreset (p, [&] (auto left, auto right) { return add (left.data(), right.data(), (int) left.size()); });
        } };
        from.player.play (std::move (request));
    };
    host.browser->player.onProblem = [this] (juce::String text) { hints.say (std::move (text)); };
}

bool MainView::isBrowserShown() const
{
    return browserView != nullptr && (getWidth() < narrowWindow ? isBrowserOverNarrow : host.browser->state.isOpen);
}

void MainView::showBrowser (bool shouldShow)
{
    (getWidth() < narrowWindow ? isBrowserOverNarrow : host.browser->state.isOpen) = shouldShow;
    resized();
    if (! shouldShow && focused == browserView.get()) focus (&arrangement);
}

void MainView::setBrowserWidth (int width)
{
    host.browser->state.width = juce::jlimit (LibraryView::narrowest, LibraryView::widest, width);
    resized();
}

//==============================================================================
void MainView::pick (const PickerRequest& request)
{
    if (! host.browser || (request.what == PickerRequest::What::effect && request.track == 0)) return;
    closePicker();
    openPicker = std::make_unique<Picker> (workspace, *host.browser, request);
    openPicker->onClose = [this] { closePicker(); };
    addAndMakeVisible (*openPicker);
    openPicker->setBounds (getLocalBounds());
    dropGuide.toFront (false);

    // The names of the tracks stay in sight, so that one sees what is there already and where the new one comes.
    const auto from = request.from.isEmpty() ? getLocalArea (&arrangement, arrangement.getLocalBounds()).withHeight (0).withWidth (0) : getLocalArea (nullptr, request.from);
    const auto names = getLocalArea (&arrangement, arrangement.getLocalBounds().withWidth (size::trackHeader));
    openPicker->placeBeside (from, arrangement.isShowing() ? names : juce::Rectangle<int>());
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

void MainView::startDrag (const juce::var& what, juce::Component& source, const juce::ScaledImage& picture)     { startDragging (what, &source, picture, true); }

void MainView::prompt (std::unique_ptr<juce::Component> content, juce::Rectangle<int> screenArea)
{
    juce::CallOutBox::launchAsynchronously (std::move (content), getLocalArea (nullptr, screenArea), this);
}

//==============================================================================
/** What is dragged from the picker goes to what lies under it. */
void MainView::dragOperationStarted (const SourceDetails&)     { if (openPicker != nullptr) openPicker->setAside (true); }
void MainView::dragOperationEnded (const SourceDetails&)       { if (openPicker != nullptr) openPicker->setAside (false); }

void MainView::itemDropped (const SourceDetails& d)
{
    const auto& items = *DraggedItems::in (d.description);
    if (! dropGuide.drop (d.localPosition, items)) return;
    if (host.browser) for (auto& item : items) host.browser->kept.noteUse (item.id());
    closePicker();
}

bool MainView::isInterestedInFileDrag (const juce::StringArray& files)
{
    return std::any_of (files.begin(), files.end(), placing::canPlace) || (isBrowserShown() && std::any_of (files.begin(), files.end(), [] (auto& f) { return juce::File (f).isDirectory(); }));
}

void MainView::fileDragMove (const juce::StringArray& files, int x, int y)      { dropGuide.moveFiles ({ x, y }, files); }

void MainView::filesDropped (const juce::StringArray& files, int x, int y)
{
    if (! dropGuide.dropFiles ({ x, y }, files) && isBrowserShown())
        for (auto& f : files) if (const juce::File folder (f); folder.isDirectory()) browserView->addFolder (folder);
}
}
