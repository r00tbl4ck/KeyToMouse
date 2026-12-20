// gui.h - the KeyToMouse settings window (pure Win32 + GDI+).
//
// Visual theme: dark "ninja hacker" terminal - near-black panels, neon green
// accents, monospace type, binary rain in the header and the operator badge
// (ZYPHOX). Every control that the system would draw in light colours
// (buttons, checkboxes, combo items, list header) is owner-drawn.
//
// The window only presents state and forwards user intent to GuiCallbacks;
// the application logic lives in App.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "remap_engine.h"
#include "win_util.h"

#include <commctrl.h>

// Name shown in the header badge and the window title.
constexpr const wchar_t* kOperatorName = L"Zyphox";

class GuiCallbacks {
public:
    virtual ~GuiCallbacks() = default;
    virtual void onToggleEnabled() = 0;
    virtual bool onAddMapping(const Mapping& mapping, std::wstring& error) = 0;
    virtual void onRemoveMapping(size_t index) = 0;
    virtual void onSave() = 0;
    virtual void onRestoreDefaults() = 0;
    virtual void onStartupChanged(bool enabled) = 0;
    virtual void onCloseToTrayChanged(bool enabled) = 0;
    virtual void onBeginCapture() = 0;
    virtual void onCancelCapture() = 0;
    virtual void onCloseRequested() = 0;
    virtual void onMinimizeRequested() = 0;
    // Called first for every window message. Return true if handled.
    virtual bool onWindowMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& result) = 0;
};

enum class StatusKind { Info, Success, Warning, Error };

class MainWindow {
public:
    MainWindow() = default;
    ~MainWindow();
    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;

    bool create(HINSTANCE instance, GuiCallbacks* callbacks, HICON bigIcon, HICON smallIcon);
    void destroy();
    HWND hwnd() const { return hwnd_; }

    void showAndActivate();
    void hide();
    bool isVisible() const;

    void setEnabledState(bool enabled);
    void setMappings(const std::vector<Mapping>& mappings);
    void setStartup(bool enabled);
    void setCloseToTray(bool enabled);
    void setStatus(const std::wstring& text, StatusKind kind);
    void setDirty(bool dirty);
    void setHookAvailable(bool available);

    // Lets the message loop give the window dialog-style keyboard navigation.
    bool preTranslate(MSG& msg);

private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK listSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR id,
                                             DWORD_PTR refData);
    LRESULT handle(UINT msg, WPARAM wParam, LPARAM lParam);

    void createControls();
    void createFonts();
    void destroyFonts();
    void layout();
    void paint(HDC hdc);
    void paintHeader(HDC hdc, int width);
    void drawToggle(const DRAWITEMSTRUCT& dis);
    void drawButton(const DRAWITEMSTRUCT& dis);
    void drawCheckbox(const DRAWITEMSTRUCT& dis);
    void drawComboItem(const DRAWITEMSTRUCT& dis);
    void drawHeaderItem(const NMCUSTOMDRAW& cd);
    LRESULT listCustomDraw(NMLVCUSTOMDRAW* cd);
    int scale(int v) const { return MulDiv(v, static_cast<int>(dpi_), 96); }
    HWND control(int id) const { return GetDlgItem(hwnd_, id); }
    bool isOnBackground(int id) const;
    bool isCheckbox(int id) const;
    bool isChecked(int id) const;
    void setChecked(int id, bool checked);
    void updateTitle();

    void onCommand(int id, int code);
    void onAdd();
    void onRemoveSelected();
    void startCapture();
    void endCapture();
    void onKeyCaptured(UINT vk);
    void selectKey(uint16_t vk);
    void updateRemoveButton();

    HWND hwnd_ = nullptr;
    HINSTANCE instance_ = nullptr;
    GuiCallbacks* cb_ = nullptr;
    UINT dpi_ = 96;

    HFONT fontBody_ = nullptr;
    HFONT fontBold_ = nullptr;
    HFONT fontTitle_ = nullptr;
    HFONT fontSmall_ = nullptr;
    HFONT fontBadge_ = nullptr;
    HBRUSH brushBackground_ = nullptr;
    HBRUSH brushCard_ = nullptr;
    HBRUSH brushInput_ = nullptr;

    std::map<int, bool> checks_;
    bool enabled_ = true;
    bool dirty_ = false;
    bool capturing_ = false;
    bool hookAvailable_ = true;
    StatusKind statusKind_ = StatusKind::Info;
    size_t mappingCount_ = 0;
};
