#include "ClapEditor.h"

#if JUCE_MAC
 #include <objc/message.h>
 #include <objc/runtime.h>
#elif JUCE_WINDOWS
 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #include <windows.h>
#endif

namespace daw::plugins::clap
{
namespace
{
#if JUCE_MAC
constexpr const char* windowApi = CLAP_WINDOW_API_COCOA;
#elif JUCE_WINDOWS
constexpr const char* windowApi = CLAP_WINDOW_API_WIN32;
#else
constexpr const char* windowApi = CLAP_WINDOW_API_X11;
#endif

#if JUCE_MAC
/** An empty view for the plugin to put its own into. The component keeps it. */
void* makeNativeWindow()
{
    const auto create = reinterpret_cast<id (*) (Class, SEL)> (objc_msgSend);
    return create (objc_getClass ("NSView"), sel_registerName ("new"));
}

void releaseNativeWindow (void* window)
{
    reinterpret_cast<void (*) (id, SEL)> (objc_msgSend) (static_cast<id> (window), sel_registerName ("release"));
}
#elif JUCE_WINDOWS
HWND makeNativeWindow()
{
    static const wchar_t* const name = L"AINativeDAWPluginHolder";
    static const bool isRegistered = []
    {
        WNDCLASSW info {};
        info.lpfnWndProc = DefWindowProcW;
        info.hInstance = GetModuleHandleW (nullptr);
        info.lpszClassName = name;
        return RegisterClassW (&info) != 0;
    }();

    return isRegistered ? CreateWindowExW (0, name, L"", WS_POPUP | WS_CLIPCHILDREN, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW (nullptr), nullptr) : nullptr;
}
#endif
}

bool ClapEditor::isPossible (const ClapHost& host)      { return host.gui != nullptr && host.gui->is_api_supported (host.plugin(), windowApi, false); }

ClapEditor* ClapEditor::create (ClapInstance& instance)
{
    if (! isPossible (instance.clapHost())) return nullptr;
    std::unique_ptr<ClapEditor> editor (new ClapEditor (instance));
    return editor->open() ? editor.release() : nullptr;
}

ClapEditor::ClapEditor (ClapInstance& instance) : AudioProcessorEditor (instance), host (instance.clapHost()), gui (*host.gui)
{
    setOpaque (true);
    addAndMakeVisible (view);
}

bool ClapEditor::open()
{
    if (! gui.create (host.plugin(), windowApi, false)) return false;
    isOpen = true;
    host.window = this;

   #if ! JUCE_MAC
    const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    setPluginScale (display != nullptr ? display->scale : 1.0);
   #endif

    takeSizeFromPlugin();
    if (gui.can_resize (host.plugin()))
    {
        setConstrainer (&constrainer);
        setResizable (true, false);
    }

    return true;
}

ClapEditor::~ClapEditor()
{
    cancelPendingUpdate();
    watchScale (nullptr);
    host.window = nullptr;
    processor.editorBeingDeleted (this);

    if (isOpen)
    {
        if (isAttached) gui.hide (host.plugin());
        gui.destroy (host.plugin());
    }

   #if JUCE_WINDOWS
    if (auto* window = static_cast<HWND> (view.getHWND())) { view.setHWND (nullptr); DestroyWindow (window); }
   #endif
}

/** The plugin gets its parent once there is a window on the screen for it. */
void ClapEditor::attach()
{
    watchScale (getPeer());
    if (isAttached || ! isOpen || getPeer() == nullptr) return;
    clap_window window {};
    window.api = windowApi;

   #if ! JUCE_MAC
    // The window can have opened on another screen.
    setPluginScale (getPeer()->getPlatformScaleFactor() * juce::Desktop::getInstance().getGlobalScaleFactor());
   #endif

   #if JUCE_MAC
    auto* native = makeNativeWindow();
    view.setView (native);
    releaseNativeWindow (native);
    window.cocoa = native;
   #elif JUCE_WINDOWS
    auto* native = makeNativeWindow();
    if (native == nullptr) return;
    view.setHWND (native);
    window.win32 = native;
   #else
    window.x11 = view.getHostWindowID();
   #endif

    isAttached = gui.set_parent (host.plugin(), &window);
    if (! isAttached) return;
    gui.show (host.plugin());
    takeSizeFromPlugin();
}

void ClapEditor::watchScale (juce::ComponentPeer* peer)
{
    if (peer == watched) return;
    if (juce::ComponentPeer::isValidPeer (watched)) watched->removeScaleFactorListener (this);
    watched = peer;
    if (watched != nullptr) watched->addScaleFactorListener (this);
}

void ClapEditor::nativeScaleFactorChanged (double now)
{
   #if JUCE_MAC
    juce::ignoreUnused (now);
   #else
    if (! isAttached) return;
    setPluginScale (now * juce::Desktop::getInstance().getGlobalScaleFactor());
    takeSizeFromPlugin();
   #endif
}

/** Plugins draw in the pixels of the screen, and we count in larger ones on a dense screen. On a Mac they don't. */
void ClapEditor::setPluginScale (double now)
{
    if (std::abs (scale - now) < 0.001 && isScaleKnown) return;
    scale = now;
    isScaleKnown = true;
    gui.set_scale (host.plugin(), scale);
}

juce::Point<int> ClapEditor::toPlugin (int width, int height) const     { return { juce::roundToInt (width * scale), juce::roundToInt (height * scale) }; }
juce::Point<int> ClapEditor::fromPlugin (int width, int height) const   { return { juce::roundToInt (width / scale), juce::roundToInt (height / scale) }; }

void ClapEditor::takeSizeFromPlugin()
{
    std::uint32_t width = 0, height = 0;
    if (! gui.get_size (host.plugin(), &width, &height) || width == 0 || height == 0) return;
    const juce::ScopedValueSetter<bool> taking (isTakingSize, true);
    const auto size = fromPlugin ((int) width, (int) height);
    setSize (size.x, size.y);
}

void ClapEditor::resized()
{
    view.setBounds (getLocalBounds());
    if (isTakingSize || ! isOpen || ! gui.can_resize (host.plugin())) return;
    const auto size = toPlugin (getWidth(), getHeight());
    gui.set_size (host.plugin(), (std::uint32_t) size.x, (std::uint32_t) size.y);
}

void ClapEditor::Constrainer::checkBounds (juce::Rectangle<int>& bounds, const juce::Rectangle<int>&, const juce::Rectangle<int>&, bool isTop, bool isLeft, bool, bool)
{
    const auto asked = editor.toPlugin (bounds.getWidth(), bounds.getHeight());
    auto width = (std::uint32_t) juce::jmax (1, asked.x), height = (std::uint32_t) juce::jmax (1, asked.y);
    if (! editor.gui.adjust_size (editor.host.plugin(), &width, &height)) return;
    const auto size = editor.fromPlugin ((int) width, (int) height);
    if (isTop)  bounds.setTop (bounds.getBottom() - size.y); else bounds.setHeight (size.y);
    if (isLeft) bounds.setLeft (bounds.getRight() - size.x); else bounds.setWidth (size.x);
}

bool ClapEditor::resizeRequested (int width, int height)
{
    wantedSize = ((juce::uint64) (juce::uint32) width << 32) | (juce::uint32) height;
    triggerAsyncUpdate();
    return true;
}

void ClapEditor::handleAsyncUpdate()
{
    const auto wanted = wantedSize.exchange (0);
    if (wanted == 0) return;
    const auto size = fromPlugin ((int) (wanted >> 32), (int) (wanted & 0xffffffff));
    setSize (size.x, size.y);
}
}
