#include "tray_manager.h"

#include <shellapi.h>

#include <cwchar>

namespace {
constexpr UINT kTrayId = 1;
}

void TrayManager::fill(NOTIFYICONDATAW& nid) const {
    nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd = owner_;
    nid.uID = kTrayId;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    nid.uCallbackMessage = WM_KTM_TRAY;
    nid.hIcon = enabled_ ? onIcon_ : offIcon_;
    wcsncpy_s(nid.szTip, enabled_ ? L"KeyToMouse // Zyphox – armed" : L"KeyToMouse // Zyphox – disarmed", _TRUNCATE);
}

bool TrayManager::add() {
    NOTIFYICONDATAW nid;
    fill(nid);
    if (!Shell_NotifyIconW(NIM_ADD, &nid)) {
        // A stale icon with the same id may still exist (e.g. after a crash).
        Shell_NotifyIconW(NIM_DELETE, &nid);
        if (!Shell_NotifyIconW(NIM_ADD, &nid)) return false;
    }
    nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &nid);
    added_ = true;
    return true;
}

bool TrayManager::create(HWND owner, HICON enabledIcon, HICON disabledIcon, bool enabled) {
    owner_ = owner;
    onIcon_ = enabledIcon;
    offIcon_ = disabledIcon;
    enabled_ = enabled;
    return add();
}

bool TrayManager::recreate() {
    added_ = false;
    return add();
}

void TrayManager::destroy() {
    if (!added_) return;
    NOTIFYICONDATAW nid;
    fill(nid);
    Shell_NotifyIconW(NIM_DELETE, &nid);
    added_ = false;
}

void TrayManager::setEnabled(bool enabled) {
    enabled_ = enabled;
    if (!added_) return;
    NOTIFYICONDATAW nid;
    fill(nid);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void TrayManager::showBalloon(const wchar_t* title, const wchar_t* text) {
    if (!added_) return;
    NOTIFYICONDATAW nid;
    fill(nid);
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_INFO | NIIF_RESPECT_QUIET_TIME;
    wcsncpy_s(nid.szInfoTitle, title, _TRUNCATE);
    wcsncpy_s(nid.szInfo, text, _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void TrayManager::showMenu(POINT pt) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING | (enabled_ ? MF_CHECKED : MF_UNCHECKED), ID_TRAY_TOGGLE, L"&Armed (remapping on)");
    AppendMenuW(menu, MF_STRING, ID_TRAY_OPEN, L"&Open settings");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_TRAY_EXIT, L"E&xit");
    SetMenuDefaultItem(menu, ID_TRAY_OPEN, FALSE);

    // Required so the menu closes when the user clicks elsewhere.
    SetForegroundWindow(owner_);
    UINT flags = TPM_RIGHTBUTTON | TPM_BOTTOMALIGN;
    flags |= GetSystemMetrics(SM_MENUDROPALIGNMENT) ? TPM_RIGHTALIGN : TPM_LEFTALIGN;
    TrackPopupMenuEx(menu, flags, pt.x, pt.y, owner_, nullptr);
    PostMessageW(owner_, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

bool TrayManager::handleCallback(WPARAM wParam, LPARAM lParam) {
    // NOTIFYICON_VERSION_4: LOWORD(lParam) = event, wParam = anchor point.
    UINT event = LOWORD(lParam);
    switch (event) {
        case NIN_SELECT:
        case NIN_KEYSELECT:
        case WM_LBUTTONDBLCLK:
            return true;
        case WM_CONTEXTMENU: {
            POINT pt = {static_cast<short>(LOWORD(wParam)), static_cast<short>(HIWORD(wParam))};
            showMenu(pt);
            return false;
        }
        default:
            return false;
    }
}
