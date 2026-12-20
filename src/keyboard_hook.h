// keyboard_hook.h - system-wide low-level keyboard hook (WH_KEYBOARD_LL).
//
// The hook runs on its own high-priority thread with a dedicated message loop,
// so a busy or modal UI can never delay keyboard input (Windows silently
// removes low-level hooks that respond too slowly). The hook callback only
// makes a decision and posts the resulting mouse action to its own queue; the
// SendInput call happens right after the callback returns.
//
// All public methods are thread-safe: they post messages to the hook thread,
// which is the only thread that touches the RemapEngine.
#pragma once

#include <atomic>
#include <vector>

#include "remap_engine.h"
#include "win_util.h"

class KeyboardHook {
public:
    KeyboardHook() = default;
    ~KeyboardHook();
    KeyboardHook(const KeyboardHook&) = delete;
    KeyboardHook& operator=(const KeyboardHook&) = delete;

    // Starts the hook thread and installs the hook. notifyWindow receives
    // WM_KTM_HOOK_STATUS and WM_KTM_KEY_CAPTURED. Returns true if the hook was
    // installed; on failure the thread keeps running so reinstall() can retry.
    bool start(HWND notifyWindow, const std::vector<Mapping>& mappings, bool enabled, bool ignoreInjected,
               DWORD* errorCode = nullptr);
    // Releases every simulated button, removes the hook and joins the thread.
    void stop();

    void setMappings(const std::vector<Mapping>& mappings);
    void setEnabled(bool enabled);
    void setIgnoreInjected(bool ignore);

    // The next fresh key press is reported via WM_KTM_KEY_CAPTURED and
    // swallowed instead of being remapped or delivered.
    void beginCapture();
    void cancelCapture();

    // Releases all simulated buttons now (lock screen, suspend, disable...).
    void releaseAll();
    // Removes and re-installs the hook (after resume / unlock, or after a
    // failed installation).
    void reinstall();

    bool installed() const { return installed_.load(); }
    bool running() const { return thread_ != nullptr; }

private:
    static DWORD WINAPI threadEntry(void* param);
    static LRESULT CALLBACK hookProc(int code, WPARAM wParam, LPARAM lParam);

    void threadMain();
    bool install();
    void uninstall();
    bool handleKey(DWORD vk, bool down);
    void doReleaseAll();
    bool post(UINT msg, WPARAM wParam = 0, LPARAM lParam = 0);

    // Accessed from any thread.
    HANDLE thread_ = nullptr;
    DWORD threadId_ = 0;
    HANDLE ready_ = nullptr;
    HWND notify_ = nullptr;
    std::atomic<bool> installed_{false};
    DWORD lastError_ = 0;

    // Hook-thread only.
    HHOOK hook_ = nullptr;
    RemapEngine engine_;
    bool ignoreInjected_ = true;
    bool capturing_ = false;
    bool physicalDown_[256] = {};

    static KeyboardHook* s_instance;
};
