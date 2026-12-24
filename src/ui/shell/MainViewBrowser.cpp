#include "MainView.h"
#include "ui/browser/Placing.h"

/** The browser at the side of the window, and dropping things from it and from outside. */
namespace daw::ui
{
namespace
{
constexpr int narrowWindow = 1200;          // the browser has to be asked for below this
}

void MainView::addBrowser()
{
    browserView = std::make_unique<BrowserView> (workspace, *host.browser);
    addChildComponent (*browserView);
    addChildComponent (browserEdge);
    workspace.onAudition = [&player = host.browser->player] (const presets::Preset* preset)
    {
        if (preset == nullptr) player.stop();
        else player.play (requestFor (std::make_shared<const presets::Preset> (*preset)));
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
    host.browser->state.width = juce::jlimit (BrowserView::narrowest, BrowserView::widest, width);
    resized();
}

//==============================================================================
bool MainView::isInterestedInFileDrag (const juce::StringArray& files)
{
    return std::any_of (files.begin(), files.end(), placing::canPlace) || (isBrowserShown() && std::any_of (files.begin(), files.end(), [] (auto& f) { return juce::File (f).isDirectory(); }));
}

void MainView::fileDragMove (const juce::StringArray& files, int x, int y)
{
    if (const auto items = placing::itemsFrom (files); ! items.empty()) dropGuide.move ({ x, y }, items);
}

void MainView::filesDropped (const juce::StringArray& files, int x, int y)
{
    if (const auto items = placing::itemsFrom (files); ! items.empty()) dropGuide.drop ({ x, y }, items);
    else if (isBrowserShown())
        for (auto& f : files) if (const juce::File folder (f); folder.isDirectory()) browserView->addFolder (folder);
}
}
