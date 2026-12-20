// main.cpp - KeyToMouse entry point.
//
// KeyToMouse maps keyboard keys to mouse buttons system-wide (by default F8 ->
// middle mouse button). See README.md for usage.
#include "win_util.h"

#include <commctrl.h>
#include <objbase.h>
#include <objidl.h>

#include <algorithm>
using std::max;
using std::min;
#include <gdiplus.h>

#include <cstdlib>
#include <exception>

#include "app.h"
#include "mouse_simulator.h"

namespace {

LONG WINAPI crashHandler(EXCEPTION_POINTERS*) {
    // Never leave a simulated mouse button pressed, even when crashing.
    MouseSimulator::emergencyReleaseAll();
    return EXCEPTION_CONTINUE_SEARCH;
}

void terminateHandler() {
    MouseSimulator::emergencyReleaseAll();
    std::abort();
}

// Forwards a second launch to the running instance and returns true.
bool activateExistingInstance() {
    HWND existing = FindWindowW(kMainWindowClass, nullptr);
    if (!existing) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(existing, &pid);
    if (pid) AllowSetForegroundWindow(pid);
    PostMessageW(existing, RegisterWindowMessageW(L"KeyToMouse.ShowWindow"), 0, 0);
    return true;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    SetUnhandledExceptionFilter(crashHandler);
    std::set_terminate(terminateHandler);

    // Per-monitor DPI awareness is declared in the manifest; this is a
    // fallback for builds without it.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    CommandLineOptions options = parseCommandLine(GetCommandLineW());

    // Single instance per user session.
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\KeyToMouse.SingleInstance.7f3c2a1e");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (!activateExistingInstance()) {
            // The other instance is still starting up; give it a moment.
            Sleep(1000);
            activateExistingInstance();
        }
        CloseHandle(mutex);
        return 0;
    }

    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES};
    InitCommonControlsEx(&icc);
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    Gdiplus::GdiplusStartupInput gdipInput;
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartup(&gdipToken, &gdipInput, nullptr);

    int exitCode = 0;
    {
        App app(options);
        exitCode = app.run(instance);
    }

    Gdiplus::GdiplusShutdown(gdipToken);
    if (SUCCEEDED(com)) CoUninitialize();
    if (mutex) {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
    }
    return exitCode;
}
