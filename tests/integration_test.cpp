// integration_test.cpp - end-to-end test of KeyToMouse.exe.
//
// Usage: integration_test.exe <path-to-KeyToMouse.exe>
//
// The test starts KeyToMouse with a private config file, then synthesizes
// keyboard input with SendInput and observes the resulting mouse and keyboard
// events through its own low-level hooks (installed before KeyToMouse's hook,
// so KeyToMouse sees every key first and the test only sees keys KeyToMouse
// let through). Simulated mouse buttons are swallowed by the test hook so
// nothing on the desktop is clicked, except in the delivery test, where a
// test window under the cursor must receive the middle click.
//
// The config sets "ignoreInjectedKeys": false so KeyToMouse accepts the
// test's synthesized keys (by default it only reacts to physical keys).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

constexpr ULONG_PTR kKtmSignature = 0x4B544D31;
constexpr UINT kCmdToggle = 40001;
constexpr UINT kCmdExit = 40003;

struct Counters {
    int middleDown = 0, middleUp = 0;
    int x1Down = 0, x1Up = 0;
    int otherMouse = 0;
    int keyDown[256] = {};
    int keyUp[256] = {};
} g;

bool g_swallowMouse = true;
int g_failures = 0;
int g_checks = 0;

void reset() { g = Counters(); }

void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) ++g_failures;
    std::printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    std::fflush(stdout);
}

LRESULT CALLBACK mouseHook(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION) {
        auto* m = reinterpret_cast<MSLLHOOKSTRUCT*>(lParam);
        if ((m->flags & LLMHF_INJECTED) && m->dwExtraInfo == kKtmSignature) {
            switch (wParam) {
                case WM_MBUTTONDOWN: ++g.middleDown; break;
                case WM_MBUTTONUP: ++g.middleUp; break;
                case WM_XBUTTONDOWN:
                    if (HIWORD(m->mouseData) == XBUTTON1) ++g.x1Down; else ++g.otherMouse;
                    break;
                case WM_XBUTTONUP:
                    if (HIWORD(m->mouseData) == XBUTTON1) ++g.x1Up; else ++g.otherMouse;
                    break;
                case WM_MOUSEMOVE: break;
                default: ++g.otherMouse; break;
            }
            if (g_swallowMouse && wParam != WM_MOUSEMOVE) return 1;
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

LRESULT CALLBACK keyboardHook(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION) {
        auto* k = reinterpret_cast<KBDLLHOOKSTRUCT*>(lParam);
        if (k->vkCode < 256) {
            if (k->flags & LLKHF_UP) ++g.keyUp[k->vkCode];
            else ++g.keyDown[k->vkCode];
        }
        // Keep test keys away from whatever window has focus.
        if (k->vkCode == VK_F8 || k->vkCode == VK_F9) return 1;
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

void pump(DWORD ms) {
    DWORD end = GetTickCount() + ms;
    while (true) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        DWORD now = GetTickCount();
        if (static_cast<LONG>(end - now) <= 0) break;
        MsgWaitForMultipleObjects(0, nullptr, FALSE, end - now, QS_ALLINPUT);
    }
}

void key(WORD vk, bool down) {
    INPUT in = {};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    in.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &in, sizeof(in));
    pump(120);
}

std::wstring tempDir() {
    wchar_t buf[MAX_PATH];
    GetTempPathW(MAX_PATH, buf);
    std::wstring dir = std::wstring(buf) + L"KeyToMouseTest" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

bool writeFile(const std::wstring& path, const std::string& text) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &w, nullptr);
    CloseHandle(f);
    return w == text.size();
}

std::string readFile(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return std::string();
    char buf[8192];
    DWORD r = 0;
    std::string out;
    while (ReadFile(f, buf, sizeof(buf), &r, nullptr) && r) out.append(buf, r);
    CloseHandle(f);
    return out;
}

struct RunningApp {
    PROCESS_INFORMATION pi = {};
    HWND hwnd = nullptr;
};

bool launch(const std::wstring& exe, const std::wstring& config, RunningApp& app) {
    std::wstring cmd = L"\"" + exe + L"\" --minimized --config \"" + config + L"\"";
    STARTUPINFOW si = {sizeof(si)};
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    if (!CreateProcessW(exe.c_str(), buf.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &app.pi)) {
        std::printf("CreateProcess failed: %lu\n", GetLastError());
        return false;
    }
    for (int i = 0; i < 100 && !app.hwnd; ++i) {
        pump(100);
        app.hwnd = FindWindowW(L"KeyToMouseMainWindow", nullptr);
    }
    pump(500);  // let the hook thread install its hook
    return app.hwnd != nullptr;
}

bool waitExit(RunningApp& app, DWORD ms) {
    DWORD end = GetTickCount() + ms;
    while (static_cast<LONG>(end - GetTickCount()) > 0) {
        if (WaitForSingleObject(app.pi.hProcess, 0) == WAIT_OBJECT_0) return true;
        pump(50);
    }
    return WaitForSingleObject(app.pi.hProcess, 0) == WAIT_OBJECT_0;
}

void closeApp(RunningApp& app) {
    if (app.hwnd) PostMessageW(app.hwnd, WM_COMMAND, kCmdExit, 0);
    if (!waitExit(app, 5000)) TerminateProcess(app.pi.hProcess, 1);
    CloseHandle(app.pi.hProcess);
    CloseHandle(app.pi.hThread);
    app = RunningApp();
}

// ---- Test window for the delivery test ------------------------------------
int g_wndMiddleDown = 0, g_wndMiddleUp = 0;

LRESULT CALLBACK testWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_MBUTTONDOWN) ++g_wndMiddleDown;
    if (msg == WM_MBUTTONUP) ++g_wndMiddleUp;
    return DefWindowProcW(h, msg, wp, lp);
}

const char* kConfig =
    "{\n"
    "  \"enabled\": true,\n"
    "  \"startWithWindows\": %s,\n"
    "  \"closeToTray\": true,\n"
    "  \"ignoreInjectedKeys\": false,\n"
    "  \"trayNoticeShown\": true,\n"
    "  \"mappings\": [\n"
    "    { \"key\": \"F8\", \"vk\": 119, \"modifiers\": [], \"button\": \"middle\" },\n"
    "    { \"key\": \"F9\", \"vk\": 120, \"modifiers\": [\"ctrl\"], \"button\": \"x1\" }\n"
    "  ]\n"
    "}\n";

std::string makeConfig(bool startup) {
    char buf[1024];
    std::snprintf(buf, sizeof(buf), kConfig, startup ? "true" : "false");
    return buf;
}

bool readRunValue(std::wstring& out) {
    wchar_t buf[2048];
    DWORD size = sizeof(buf);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", L"KeyToMouse",
                     RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS)
        return false;
    out = buf;
    return true;
}

void restoreRunValue(bool had, const std::wstring& value) {
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &k, nullptr) != ERROR_SUCCESS)
        return;
    if (had)
        RegSetValueExW(k, L"KeyToMouse", 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                       static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    else
        RegDeleteValueW(k, L"KeyToMouse");
    RegCloseKey(k);
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        std::printf("usage: integration_test <path-to-KeyToMouse.exe>\n");
        return 2;
    }
    std::wstring exe = argv[1];
    std::wstring dir = tempDir();
    std::wstring config = dir + L"\\config.json";

    if (FindWindowW(L"KeyToMouseMainWindow", nullptr)) {
        std::printf("KeyToMouse is already running; exit it before running the integration test.\n");
        return 2;
    }

    std::wstring previousRun;
    bool hadRun = readRunValue(previousRun);

    // Our hooks go in first so KeyToMouse's hook (installed later) runs first.
    HHOOK mh = SetWindowsHookExW(WH_MOUSE_LL, mouseHook, GetModuleHandleW(nullptr), 0);
    HHOOK kh = SetWindowsHookExW(WH_KEYBOARD_LL, keyboardHook, GetModuleHandleW(nullptr), 0);
    if (!mh || !kh) {
        std::printf("could not install test hooks (%lu)\n", GetLastError());
        return 2;
    }

    // ---------------------------------------------------------------------
    std::printf("1. Startup: settings load and autostart registration\n");
    writeFile(config, makeConfig(true));
    RunningApp app;
    check(launch(exe, config, app), "KeyToMouse started and created its window");
    if (!app.hwnd) return 1;
    std::wstring run;
    check(readRunValue(run), "Run registry entry created (startWithWindows=true)");
    check(run.find(L"--minimized") != std::wstring::npos && run.find(config) != std::wstring::npos,
          "Run entry starts minimized with this config file");

    // ---------------------------------------------------------------------
    std::printf("2. F8 -> middle button: press, hold (auto-repeat), release\n");
    reset();
    key(VK_F8, true);
    check(g.middleDown == 1 && g.middleUp == 0, "F8 down -> exactly one middle button down");
    check(g.keyDown[VK_F8] == 0, "F8 down is not delivered to applications");
    for (int i = 0; i < 5; ++i) key(VK_F8, true);  // auto-repeat
    check(g.middleDown == 1 && g.middleUp == 0, "holding F8 (auto-repeat x5) keeps button held, no extra downs");
    key(VK_F8, false);
    check(g.middleUp == 1, "F8 up -> middle button up");
    check(g.keyUp[VK_F8] == 0, "F8 up is not delivered to applications");
    check(g.otherMouse == 0, "no other mouse buttons were touched");

    // ---------------------------------------------------------------------
    std::printf("3. Unmapped keys and modifier combinations\n");
    reset();
    key(VK_F9, true);
    key(VK_F9, false);
    check(g.keyDown[VK_F9] == 1 && g.keyUp[VK_F9] == 1, "F9 without Ctrl passes through unchanged");
    check(g.x1Down == 0 && g.middleDown == 0, "F9 without Ctrl does not click");
    key('A', true);
    key('A', false);
    check(g.keyDown['A'] == 1 && g.keyUp['A'] == 1, "normal typing (A) passes through");

    reset();
    key(VK_LCONTROL, true);
    key(VK_F9, true);
    check(g.x1Down == 1, "Ctrl+F9 -> mouse button 4 down");
    key(VK_LCONTROL, false);  // release Ctrl first
    key(VK_F9, false);
    check(g.x1Up == 1, "releasing F9 after Ctrl still releases mouse button 4");
    check(g.keyDown[VK_LCONTROL] == 1 && g.keyUp[VK_LCONTROL] == 1, "Ctrl itself passes through");
    check(g.keyDown[VK_F9] == 0 && g.keyUp[VK_F9] == 0, "Ctrl+F9 is not delivered to applications");

    reset();
    key(VK_LSHIFT, true);
    key(VK_F8, true);
    key(VK_F8, false);
    key(VK_LSHIFT, false);
    check(g.middleDown == 1 && g.middleUp == 1, "Shift+F8 -> Shift+middle click (modifier kept)");

    // ---------------------------------------------------------------------
    std::printf("4. Disable remapping\n");
    PostMessageW(app.hwnd, WM_COMMAND, kCmdToggle, 0);
    pump(300);
    reset();
    key(VK_F8, true);
    key(VK_F8, false);
    check(g.middleDown == 0 && g.middleUp == 0, "disabled: F8 does not click");
    check(g.keyDown[VK_F8] == 1 && g.keyUp[VK_F8] == 1, "disabled: F8 behaves like a normal key");

    std::printf("5. Disable while the key is held\n");
    PostMessageW(app.hwnd, WM_COMMAND, kCmdToggle, 0);  // enable
    pump(300);
    reset();
    key(VK_F8, true);
    check(g.middleDown == 1, "enabled again: F8 down -> middle down");
    PostMessageW(app.hwnd, WM_COMMAND, kCmdToggle, 0);  // disable while held
    pump(300);
    check(g.middleUp == 1, "disabling releases the held middle button immediately");
    key(VK_F8, false);
    check(g.keyUp[VK_F8] == 0, "the orphan F8 key-up is swallowed");
    PostMessageW(app.hwnd, WM_COMMAND, kCmdToggle, 0);  // enable (back to saved state)
    pump(300);

    // ---------------------------------------------------------------------
    std::printf("6. Exit while holding the key\n");
    reset();
    key(VK_F8, true);
    check(g.middleDown == 1, "F8 held -> middle down");
    PostMessageW(app.hwnd, WM_COMMAND, kCmdExit, 0);
    bool exited = waitExit(app, 5000);
    check(exited, "application exits promptly (no unsaved-changes prompt)");
    pump(200);
    check(g.middleUp == 1, "middle button was released on exit");
    key(VK_F8, false);
    if (!exited) TerminateProcess(app.pi.hProcess, 1);
    CloseHandle(app.pi.hProcess);
    CloseHandle(app.pi.hThread);
    app = RunningApp();

    // ---------------------------------------------------------------------
    std::printf("7. Delivery to a real window\n");
    writeFile(config, makeConfig(false));
    check(launch(exe, config, app), "KeyToMouse restarted");
    std::wstring dummy;
    check(!readRunValue(dummy), "Run registry entry removed (startWithWindows=false)");

    WNDCLASSW wc = {};
    wc.lpfnWndProc = testWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"KtmTestTarget";
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
    RegisterClassW(&wc);
    POINT pt;
    GetCursorPos(&pt);
    HWND target = CreateWindowExW(WS_EX_TOPMOST, L"KtmTestTarget", L"KeyToMouse test target", WS_POPUP | WS_VISIBLE,
                                  pt.x - 150, pt.y - 150, 300, 300, nullptr, nullptr, wc.hInstance, nullptr);
    SetForegroundWindow(target);
    pump(500);
    g_swallowMouse = false;
    g_wndMiddleDown = g_wndMiddleUp = 0;
    key(VK_F8, true);
    pump(200);
    check(g_wndMiddleDown == 1, "window under the cursor received WM_MBUTTONDOWN");
    key(VK_F8, false);
    pump(200);
    check(g_wndMiddleUp == 1, "window under the cursor received WM_MBUTTONUP");
    g_swallowMouse = true;
    DestroyWindow(target);
    closeApp(app);

    // ---------------------------------------------------------------------
    std::printf("8. Settings file untouched by a clean run\n");
    std::string after = readFile(config);
    check(after == makeConfig(false), "config file unchanged (no unsaved state written)");

    UnhookWindowsHookEx(mh);
    UnhookWindowsHookEx(kh);
    restoreRunValue(hadRun, previousRun);
    DeleteFileW(config.c_str());
    RemoveDirectoryW(dir.c_str());

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
