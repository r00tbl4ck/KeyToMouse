// tray_manager.h - notification-area (system tray) icon and its menu.
#pragma once

#include "win_util.h"

#include <shellapi.h>

class TrayManager {
public:
    // owner receives WM_KTM_TRAY callbacks and WM_COMMAND for menu items.
    bool create(HWND owner, HICON enabledIcon, HICON disabledIcon, bool enabled);
    void destroy();
    // Call when Explorer restarts (registered "TaskbarCreated" message).
    bool recreate();

    void setEnabled(bool enabled);
    void showBalloon(const wchar_t* title, const wchar_t* text);
    // Shows the context menu at the given screen point; selection arrives as
    // WM_COMMAND (ID_TRAY_*) on the owner window.
    void showMenu(POINT pt);

    // Interprets a WM_KTM_TRAY message. Returns true if the main window
    // should be opened (left click / keyboard select).
    bool handleCallback(WPARAM wParam, LPARAM lParam);

private:
    bool add();
    void fill(NOTIFYICONDATAW& nid) const;

    HWND owner_ = nullptr;
    HICON onIcon_ = nullptr;
    HICON offIcon_ = nullptr;
    bool enabled_ = true;
    bool added_ = false;
};
