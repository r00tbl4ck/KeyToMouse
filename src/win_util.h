// win_util.h - small Windows helpers shared by the Win32 modules.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <string>

std::wstring toWide(const std::string& utf8);
std::string toUtf8(const std::wstring& wide);

// Full path of the running executable.
std::wstring executablePath();

// Messages exchanged between modules (all posted to the main window).
enum AppMessage : UINT {
    WM_KTM_KEY_CAPTURED = WM_APP + 50,  // wParam = virtual-key code captured by "Detect key"
    WM_KTM_HOOK_STATUS = WM_APP + 51,   // wParam = 1 installed / 0 failed, lParam = Win32 error
    WM_KTM_TRAY = WM_APP + 52,          // tray icon callback
};

// Menu / command identifiers shared between the tray menu and the window.
enum CommandId : UINT {
    ID_TRAY_TOGGLE = 40001,
    ID_TRAY_OPEN = 40002,
    ID_TRAY_EXIT = 40003,
};

constexpr const wchar_t* kMainWindowClass = L"KeyToMouseMainWindow";
constexpr const wchar_t* kAppName = L"KeyToMouse";
