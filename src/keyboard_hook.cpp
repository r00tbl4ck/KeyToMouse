#include "keyboard_hook.h"

#include "mouse_simulator.h"

KeyboardHook* KeyboardHook::s_instance = nullptr;

namespace {

// Messages handled by the hook thread's loop.
enum HookThreadMessage : UINT {
    KH_SET_MAPPINGS = WM_APP + 1,  // lParam = std::vector<Mapping>* (owned by receiver)
    KH_SET_ENABLED,                // wParam = 0/1
    KH_SET_IGNORE_INJECTED,        // wParam = 0/1
    KH_CAPTURE,                    // wParam = 0/1
    KH_RELEASE_ALL,
    KH_REINSTALL,
    KH_MOUSE,  // wParam = MouseButton, lParam = 1 down / 0 up
};

uint8_t currentModifiers() {
    // For an LL hook, GetAsyncKeyState reflects all keys delivered before the
    // current event, which is exactly the set of modifiers being held.
    uint8_t m = 0;
    if (GetAsyncKeyState(VK_CONTROL) & 0x8000) m |= Mod::Ctrl;
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000) m |= Mod::Shift;
    if (GetAsyncKeyState(VK_MENU) & 0x8000) m |= Mod::Alt;
    if ((GetAsyncKeyState(VK_LWIN) & 0x8000) || (GetAsyncKeyState(VK_RWIN) & 0x8000)) m |= Mod::Win;
    return m;
}

}  // namespace

KeyboardHook::~KeyboardHook() { stop(); }

bool KeyboardHook::start(HWND notifyWindow, const std::vector<Mapping>& mappings, bool enabled, bool ignoreInjected,
                         DWORD* errorCode) {
    if (thread_) return installed_;
    notify_ = notifyWindow;
    engine_.setMappings(mappings);
    engine_.setEnabled(enabled);
    ignoreInjected_ = ignoreInjected;

    ready_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    thread_ = CreateThread(nullptr, 0, &KeyboardHook::threadEntry, this, 0, &threadId_);
    if (!thread_) {
        lastError_ = GetLastError();
        CloseHandle(ready_);
        ready_ = nullptr;
        if (errorCode) *errorCode = lastError_;
        return false;
    }
    WaitForSingleObject(ready_, 10000);
    CloseHandle(ready_);
    ready_ = nullptr;
    if (errorCode) *errorCode = lastError_;
    return installed_;
}

void KeyboardHook::stop() {
    if (!thread_) return;
    PostThreadMessageW(threadId_, WM_QUIT, 0, 0);
    if (WaitForSingleObject(thread_, 5000) == WAIT_TIMEOUT) {
        // Should never happen; make sure no button stays pressed anyway.
        MouseSimulator::releaseAll();
    }
    CloseHandle(thread_);
    thread_ = nullptr;
    threadId_ = 0;
    installed_ = false;
}

bool KeyboardHook::post(UINT msg, WPARAM wParam, LPARAM lParam) {
    if (!threadId_) return false;
    return PostThreadMessageW(threadId_, msg, wParam, lParam) != FALSE;
}

void KeyboardHook::setMappings(const std::vector<Mapping>& mappings) {
    auto* copy = new std::vector<Mapping>(mappings);
    if (!post(KH_SET_MAPPINGS, 0, reinterpret_cast<LPARAM>(copy))) delete copy;
}

void KeyboardHook::setEnabled(bool enabled) { post(KH_SET_ENABLED, enabled ? 1 : 0); }
void KeyboardHook::setIgnoreInjected(bool ignore) { post(KH_SET_IGNORE_INJECTED, ignore ? 1 : 0); }
void KeyboardHook::beginCapture() { post(KH_CAPTURE, 1); }
void KeyboardHook::cancelCapture() { post(KH_CAPTURE, 0); }
void KeyboardHook::releaseAll() { post(KH_RELEASE_ALL); }
void KeyboardHook::reinstall() { post(KH_REINSTALL); }

DWORD WINAPI KeyboardHook::threadEntry(void* param) {
    static_cast<KeyboardHook*>(param)->threadMain();
    return 0;
}

bool KeyboardHook::install() {
    uninstall();
    hook_ = SetWindowsHookExW(WH_KEYBOARD_LL, &KeyboardHook::hookProc, GetModuleHandleW(nullptr), 0);
    lastError_ = hook_ ? 0 : GetLastError();
    installed_ = hook_ != nullptr;
    if (notify_) PostMessageW(notify_, WM_KTM_HOOK_STATUS, installed_ ? 1 : 0, static_cast<LPARAM>(lastError_));
    return installed_;
}

void KeyboardHook::uninstall() {
    if (hook_) {
        UnhookWindowsHookEx(hook_);
        hook_ = nullptr;
    }
    installed_ = false;
}

void KeyboardHook::doReleaseAll() {
    for (MouseButton b : engine_.releaseAll()) MouseSimulator::release(b);
    MouseSimulator::releaseAll();  // belt and braces: nothing may stay pressed
}

void KeyboardHook::threadMain() {
    // Force creation of the thread's message queue before signalling ready.
    MSG msg;
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);

    s_instance = this;
    install();
    SetEvent(ready_);

    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        switch (msg.message) {
            case KH_MOUSE: {
                auto b = static_cast<MouseButton>(msg.wParam);
                if (msg.lParam) MouseSimulator::press(b);
                else MouseSimulator::release(b);
                break;
            }
            case KH_SET_MAPPINGS: {
                auto* list = reinterpret_cast<std::vector<Mapping>*>(msg.lParam);
                if (list) {
                    engine_.setMappings(std::move(*list));
                    delete list;
                }
                break;
            }
            case KH_SET_ENABLED:
                engine_.setEnabled(msg.wParam != 0);
                if (msg.wParam == 0) doReleaseAll();
                break;
            case KH_SET_IGNORE_INJECTED: ignoreInjected_ = msg.wParam != 0; break;
            case KH_CAPTURE: capturing_ = msg.wParam != 0; break;
            case KH_RELEASE_ALL:
                doReleaseAll();
                MouseSimulator::retryFailedReleases();
                break;
            case KH_REINSTALL:
                doReleaseAll();
                for (bool& d : physicalDown_) d = false;
                install();
                break;
            default:
                // Thread messages have no window; nothing else to dispatch.
                break;
        }
    }

    // WM_QUIT: application is exiting. Release everything before unhooking so
    // no simulated button can stay pressed.
    doReleaseAll();
    uninstall();
    s_instance = nullptr;

    // Free any SET_MAPPINGS payloads that were still queued.
    while (PeekMessageW(&msg, nullptr, KH_SET_MAPPINGS, KH_SET_MAPPINGS, PM_REMOVE))
        delete reinterpret_cast<std::vector<Mapping>*>(msg.lParam);
}

bool KeyboardHook::handleKey(DWORD vk, bool down) {
    if (vk == 0 || vk > 255) return false;
    bool wasDown = physicalDown_[vk];
    physicalDown_[vk] = down;

    if (capturing_ && down && !wasDown) {
        capturing_ = false;
        engine_.markSwallowUp(static_cast<uint16_t>(vk));
        if (notify_) PostMessageW(notify_, WM_KTM_KEY_CAPTURED, vk, 0);
        return true;
    }

    KeyDecision d = engine_.onKey(static_cast<uint16_t>(vk), down, currentModifiers());
    if (d.press != MouseButton::None) PostThreadMessageW(threadId_, KH_MOUSE, static_cast<WPARAM>(d.press), 1);
    if (d.release != MouseButton::None) PostThreadMessageW(threadId_, KH_MOUSE, static_cast<WPARAM>(d.release), 0);
    return d.swallow;
}

LRESULT CALLBACK KeyboardHook::hookProc(int code, WPARAM wParam, LPARAM lParam) {
    KeyboardHook* self = s_instance;
    if (code == HC_ACTION && self) {
        const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        bool injected = (k->flags & LLKHF_INJECTED) != 0;
        // Never process our own synthesized input (recursion guard), and by
        // default ignore input synthesized by other software too.
        bool skip = injected && (self->ignoreInjected_ || k->dwExtraInfo == MouseSimulator::kSignature);
        if (!skip) {
            bool down = (k->flags & LLKHF_UP) == 0;
            (void)wParam;
            if (self->handleKey(k->vkCode, down)) return 1;  // swallow
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}
