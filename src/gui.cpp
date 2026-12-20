#include "gui.h"

#include <algorithm>
// GDI+ needs min/max in scope; windows.h has NOMINMAX defined.
using std::max;
using std::min;

#include <commctrl.h>
#include <dwmapi.h>
#include <objidl.h>
#include <gdiplus.h>
#include <uxtheme.h>
#include <windowsx.h>

#include <cmath>
#include <cwctype>

#include "key_names.h"

namespace {

// ---- Control identifiers --------------------------------------------------
enum ControlId : int {
    IDC_TITLE = 1001,  // reserved (title is painted, not a control)
    IDC_SUBTITLE,      // reserved
    IDC_TOGGLE_LABEL,
    IDC_TOGGLE,
    IDC_HDR_ADD,
    IDC_LBL_KEY,
    IDC_KEY_COMBO,
    IDC_DETECT,
    IDC_LBL_MODS,
    IDC_MOD_CTRL,
    IDC_MOD_SHIFT,
    IDC_MOD_ALT,
    IDC_MOD_WIN,
    IDC_LBL_BUTTON,
    IDC_BUTTON_COMBO,
    IDC_ADD,
    IDC_HDR_LIST,
    IDC_LIST,
    IDC_HINT,
    IDC_REMOVE,
    IDC_STARTUP,
    IDC_CLOSE_TO_TRAY,
    IDC_STATUS,
    IDC_RESTORE,
    IDC_SAVE,
};

constexpr UINT_PTR kCaptureTimer = 1;
constexpr UINT kCaptureTimeoutMs = 10000;

// ---- Layout (96-DPI design units, client area 600 x 632) ------------------
constexpr int kClientWidth = 600;
constexpr int kClientHeight = 632;
constexpr int kHeaderHeight = 88;

struct Placement {
    int id, x, y, w, h;
};
const Placement kPlacements[] = {
    {IDC_TOGGLE_LABEL, 360, 31, 160, 22},
    {IDC_TOGGLE, 528, 28, 48, 28},

    {IDC_HDR_ADD, 32, 104, 300, 22},
    {IDC_LBL_KEY, 32, 139, 108, 20},
    {IDC_KEY_COMBO, 144, 134, 260, 360},
    {IDC_DETECT, 412, 132, 156, 32},
    {IDC_LBL_MODS, 32, 177, 108, 20},
    {IDC_MOD_CTRL, 144, 175, 66, 24},
    {IDC_MOD_SHIFT, 212, 175, 74, 24},
    {IDC_MOD_ALT, 288, 175, 56, 24},
    {IDC_MOD_WIN, 346, 175, 58, 24},
    {IDC_LBL_BUTTON, 32, 215, 108, 20},
    {IDC_BUTTON_COMBO, 144, 210, 260, 220},
    {IDC_ADD, 412, 208, 156, 32},

    {IDC_HDR_LIST, 32, 272, 300, 22},
    {IDC_LIST, 33, 299, 534, 132},
    {IDC_HINT, 32, 440, 372, 40},
    {IDC_REMOVE, 412, 442, 156, 32},

    {IDC_STARTUP, 32, 504, 530, 24},
    {IDC_CLOSE_TO_TRAY, 32, 534, 530, 24},

    {IDC_STATUS, 24, 582, 264, 42},
    {IDC_RESTORE, 296, 584, 140, 32},
    {IDC_SAVE, 444, 584, 132, 32},
};

struct CardRect {
    int x, y, w, h;
};
const CardRect kCards[] = {
    {16, 92, 568, 160},   // add mapping
    {16, 260, 568, 224},  // active mappings
    {16, 492, 568, 76},   // options
};
const CardRect kListFrame = {32, 298, 536, 134};

// ---- Colours: ninja hacker terminal -----------------------------------------
const COLORREF kColorBackground = RGB(7, 11, 9);
const COLORREF kColorCard = RGB(13, 20, 16);
const COLORREF kColorInput = RGB(9, 15, 12);
const COLORREF kColorCardBorder = RGB(26, 56, 40);
const COLORREF kColorAccent = RGB(0, 255, 136);       // neon green
const COLORREF kColorAccentDim = RGB(0, 150, 82);
const COLORREF kColorSelection = RGB(0, 70, 40);
const COLORREF kColorText = RGB(205, 255, 220);
const COLORREF kColorTextSecondary = RGB(96, 160, 122);
const COLORREF kColorMuted = RGB(60, 92, 74);
const COLORREF kColorWarning = RGB(255, 196, 64);
const COLORREF kColorError = RGB(255, 72, 96);
const COLORREF kColorRain = RGB(0, 52, 28);
const COLORREF kColorRainHead = RGB(0, 110, 58);

Gdiplus::Color toGdip(COLORREF c, BYTE alpha = 255) {
    return Gdiplus::Color(alpha, GetRValue(c), GetGValue(c), GetBValue(c));
}

bool fontFamilyExists(const wchar_t* face) {
    HDC dc = GetDC(nullptr);
    LOGFONTW lf = {};
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy_s(lf.lfFaceName, face, _TRUNCATE);
    bool found = false;
    EnumFontFamiliesExW(
        dc, &lf,
        [](const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM lp) -> int {
            *reinterpret_cast<bool*>(lp) = true;
            return 0;
        },
        reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, dc);
    return found;
}

const wchar_t* monospaceFace() {
    static const wchar_t* face = nullptr;
    if (!face) {
        for (const wchar_t* candidate : {L"Cascadia Mono", L"Cascadia Code", L"Consolas", L"Lucida Console"}) {
            if (fontFamilyExists(candidate)) {
                face = candidate;
                break;
            }
        }
        if (!face) face = L"Courier New";
    }
    return face;
}

HFONT makeFont(const wchar_t* face, int pixelHeight, int weight) {
    LOGFONTW lf = {};
    lf.lfHeight = -pixelHeight;
    lf.lfWeight = weight;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    lf.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
    wcsncpy_s(lf.lfFaceName, face, _TRUNCATE);
    return CreateFontIndirectW(&lf);
}

void addRoundRect(Gdiplus::GraphicsPath& path, Gdiplus::RectF r, float radius) {
    float d = radius * 2.0f;
    if (d > r.Height) d = r.Height;
    if (d > r.Width) d = r.Width;
    if (d <= 0.0f) {
        path.AddRectangle(r);
        return;
    }
    path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0.0f, 90.0f);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

// Four-pointed throwing star centred at (cx, cy).
void drawShuriken(Gdiplus::Graphics& g, float cx, float cy, float radius, COLORREF color, COLORREF hole) {
    Gdiplus::PointF pts[8];
    for (int i = 0; i < 8; ++i) {
        float angle = static_cast<float>(i) * 3.14159265f / 4.0f - 3.14159265f / 2.0f + 0.35f;
        float r = (i % 2 == 0) ? radius : radius * 0.34f;
        pts[i] = Gdiplus::PointF(cx + r * std::cos(angle), cy + r * std::sin(angle));
    }
    Gdiplus::SolidBrush b(toGdip(color));
    g.FillPolygon(&b, pts, 8);
    Gdiplus::SolidBrush h(toGdip(hole));
    float hr = radius * 0.16f;
    g.FillEllipse(&h, cx - hr, cy - hr, hr * 2.0f, hr * 2.0f);
}

// Short neon "HUD" brackets on the corners of a rectangle.
void drawCornerBrackets(Gdiplus::Graphics& g, Gdiplus::RectF r, float len, float width, COLORREF color) {
    Gdiplus::Pen pen(toGdip(color, 210), width);
    float x0 = r.X, y0 = r.Y, x1 = r.X + r.Width, y1 = r.Y + r.Height;
    g.DrawLine(&pen, x0, y0 + len, x0, y0);
    g.DrawLine(&pen, x0, y0, x0 + len, y0);
    g.DrawLine(&pen, x1 - len, y0, x1, y0);
    g.DrawLine(&pen, x1, y0, x1, y0 + len);
    g.DrawLine(&pen, x0, y1 - len, x0, y1);
    g.DrawLine(&pen, x0, y1, x0 + len, y1);
    g.DrawLine(&pen, x1 - len, y1, x1, y1);
    g.DrawLine(&pen, x1, y1, x1, y1 - len);
}

std::wstring mappingKeyText(const Mapping& m) { return toWide(keyLabel(m.vk)); }

std::wstring mappingModsText(const Mapping& m) {
    std::string s = modifiersToString(m.modifiers);
    return s.empty() ? L"--" : toWide(s);
}

std::wstring windowTextOf(HWND h) {
    int n = GetWindowTextLengthW(h);
    std::wstring s(static_cast<size_t>(n) + 1, L'\0');
    GetWindowTextW(h, &s[0], n + 1);
    s.resize(static_cast<size_t>(n));
    return s;
}

}  // namespace

MainWindow::~MainWindow() { destroy(); }

bool MainWindow::create(HINSTANCE instance, GuiCallbacks* callbacks, HICON bigIcon, HICON smallIcon) {
    instance_ = instance;
    cb_ = callbacks;
    brushBackground_ = CreateSolidBrush(kColorBackground);
    brushCard_ = CreateSolidBrush(kColorCard);
    brushInput_ = CreateSolidBrush(kColorInput);

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &MainWindow::wndProc;
    wc.hInstance = instance;
    wc.hIcon = bigIcon;
    wc.hIconSm = smallIcon;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;  // painted in WM_PAINT
    wc.lpszClassName = kMainWindowClass;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    const DWORD exStyle = WS_EX_CONTROLPARENT | WS_EX_APPWINDOW;
    hwnd_ = CreateWindowExW(exStyle, kMainWindowClass, kAppName, style, CW_USEDEFAULT, CW_USEDEFAULT, kClientWidth,
                            kClientHeight, nullptr, nullptr, instance, this);
    if (!hwnd_) return false;

    dpi_ = GetDpiForWindow(hwnd_);
    if (dpi_ == 0) dpi_ = 96;

    // Size the window for the current DPI and centre it on the work area.
    RECT rc = {0, 0, scale(kClientWidth), scale(kClientHeight)};
    AdjustWindowRectExForDpi(&rc, style, FALSE, exStyle, dpi_);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    POINT cursor;
    GetCursorPos(&cursor);
    GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY), &mi);
    int x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2;
    int y = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - h) / 2;
    SetWindowPos(hwnd_, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);

    // Dark title bar with neon caption text and border (Windows 11; the
    // attributes are ignored silently on older systems).
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd_, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    COLORREF caption = kColorBackground, captionText = kColorAccent, border = kColorAccentDim;
    DwmSetWindowAttribute(hwnd_, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof(caption));
    DwmSetWindowAttribute(hwnd_, 36 /* DWMWA_TEXT_COLOR */, &captionText, sizeof(captionText));
    DwmSetWindowAttribute(hwnd_, 34 /* DWMWA_BORDER_COLOR */, &border, sizeof(border));
    int corner = 2; /* DWMWCP_ROUND */
    DwmSetWindowAttribute(hwnd_, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof(corner));

    createFonts();
    createControls();
    layout();
    updateTitle();
    return true;
}

void MainWindow::destroy() {
    if (hwnd_) {
        KillTimer(hwnd_, kCaptureTimer);
        RemoveWindowSubclass(control(IDC_LIST), &MainWindow::listSubclassProc, 1);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    destroyFonts();
    for (HBRUSH* b : {&brushBackground_, &brushCard_, &brushInput_}) {
        if (*b) DeleteObject(*b);
        *b = nullptr;
    }
}

void MainWindow::createFonts() {
    destroyFonts();
    const wchar_t* mono = monospaceFace();
    fontBody_ = makeFont(mono, scale(14), FW_NORMAL);
    fontBold_ = makeFont(mono, scale(14), FW_BOLD);
    fontTitle_ = makeFont(mono, scale(30), FW_BOLD);
    fontSmall_ = makeFont(mono, scale(12), FW_NORMAL);
    fontBadge_ = makeFont(mono, scale(13), FW_BOLD);
}

void MainWindow::destroyFonts() {
    for (HFONT* f : {&fontBody_, &fontBold_, &fontTitle_, &fontSmall_, &fontBadge_}) {
        if (*f) DeleteObject(*f);
        *f = nullptr;
    }
}

void MainWindow::createControls() {
    auto make = [this](const wchar_t* cls, const wchar_t* text, DWORD style, int id, DWORD exStyle = 0) {
        return CreateWindowExW(exStyle, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, hwnd_,
                               reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
    };
    const DWORD comboStyle = CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL | WS_TABSTOP;
    const DWORD ownerButton = BS_OWNERDRAW | WS_TABSTOP;

    make(L"STATIC", L"remap: ARMED", SS_RIGHT | SS_NOPREFIX | SS_NOTIFY, IDC_TOGGLE_LABEL);
    make(L"BUTTON", L"Enable remapping", ownerButton, IDC_TOGGLE);

    make(L"STATIC", L"// add mapping", SS_LEFT | SS_NOPREFIX, IDC_HDR_ADD);
    make(L"STATIC", L"key", SS_LEFT, IDC_LBL_KEY);
    HWND keyCombo = make(WC_COMBOBOXW, L"", comboStyle, IDC_KEY_COMBO);
    make(L"BUTTON", L"Detect key…", ownerButton, IDC_DETECT);
    make(L"STATIC", L"modifiers", SS_LEFT, IDC_LBL_MODS);
    make(L"BUTTON", L"Ctrl", ownerButton, IDC_MOD_CTRL);
    make(L"BUTTON", L"Shift", ownerButton, IDC_MOD_SHIFT);
    make(L"BUTTON", L"Alt", ownerButton, IDC_MOD_ALT);
    make(L"BUTTON", L"Win", ownerButton, IDC_MOD_WIN);
    make(L"STATIC", L"mouse btn", SS_LEFT, IDC_LBL_BUTTON);
    HWND buttonCombo = make(WC_COMBOBOXW, L"", comboStyle, IDC_BUTTON_COMBO);
    make(L"BUTTON", L"Add mapping", ownerButton, IDC_ADD);

    make(L"STATIC", L"// active mappings", SS_LEFT | SS_NOPREFIX, IDC_HDR_LIST);
    HWND list = make(WC_LISTVIEWW, L"",
                     LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_TABSTOP, IDC_LIST);
    make(L"STATIC",
         L"hold key = hold button. also fires with Ctrl/Shift/Alt held.",
         SS_LEFT | SS_NOPREFIX, IDC_HINT);
    make(L"BUTTON", L"Remove mapping", ownerButton | WS_DISABLED, IDC_REMOVE);

    make(L"BUTTON", L"Launch KeyToMouse when Windows starts", ownerButton, IDC_STARTUP);
    make(L"BUTTON", L"Stay in the system tray when the window is closed", ownerButton, IDC_CLOSE_TO_TRAY);

    make(L"STATIC", L"", SS_LEFT | SS_NOPREFIX, IDC_STATUS);
    make(L"BUTTON", L"Restore defaults", ownerButton, IDC_RESTORE);
    make(L"BUTTON", L"Save settings", ownerButton, IDC_SAVE);

    // Dark scrollbars / combo frames on Windows 11 (ignored where unavailable).
    SetWindowTheme(keyCombo, L"DarkMode_CFD", nullptr);
    SetWindowTheme(buttonCombo, L"DarkMode_CFD", nullptr);

    // Key list.
    for (const KeyInfo& k : allKeys()) {
        int idx = static_cast<int>(
            SendMessageW(keyCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(toWide(k.label).c_str())));
        SendMessageW(keyCombo, CB_SETITEMDATA, idx, k.vk);
    }
    selectKey(0x77);  // F8

    // Mouse buttons.
    for (MouseButton b : allMouseButtons()) {
        int idx = static_cast<int>(SendMessageW(buttonCombo, CB_ADDSTRING, 0,
                                                reinterpret_cast<LPARAM>(toWide(mouseButtonLabel(b)).c_str())));
        SendMessageW(buttonCombo, CB_SETITEMDATA, idx, static_cast<LPARAM>(b));
    }
    SendMessageW(buttonCombo, CB_SETCURSEL, 0, 0);

    // Mapping list: dark colours, custom-drawn selection and header.
    SetWindowTheme(list, L"DarkMode_Explorer", nullptr);
    ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
    ListView_SetBkColor(list, kColorInput);
    ListView_SetTextBkColor(list, kColorInput);
    ListView_SetTextColor(list, kColorText);
    const wchar_t* headers[] = {L"KEY", L"MODIFIERS", L"MOUSE BUTTON"};
    for (int i = 0; i < 3; ++i) {
        LVCOLUMNW col = {};
        col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        col.pszText = const_cast<wchar_t*>(headers[i]);
        col.cx = 100;
        col.iSubItem = i;
        ListView_InsertColumn(list, i, &col);
    }
    SetWindowSubclass(list, &MainWindow::listSubclassProc, 1, reinterpret_cast<DWORD_PTR>(this));

    setChecked(IDC_CLOSE_TO_TRAY, true);
}

void MainWindow::layout() {
    HDWP dwp = BeginDeferWindowPos(static_cast<int>(sizeof(kPlacements) / sizeof(kPlacements[0])));
    for (const Placement& p : kPlacements) {
        HWND c = control(p.id);
        if (!c) continue;
        if (dwp)
            dwp = DeferWindowPos(dwp, c, nullptr, scale(p.x), scale(p.y), scale(p.w), scale(p.h),
                                 SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (dwp) EndDeferWindowPos(dwp);

    for (const Placement& p : kPlacements) {
        HFONT f = fontBody_;
        if (p.id == IDC_HDR_ADD || p.id == IDC_HDR_LIST || p.id == IDC_TOGGLE_LABEL) f = fontBold_;
        else if (p.id == IDC_HINT || p.id == IDC_STATUS || p.id == IDC_LBL_KEY || p.id == IDC_LBL_MODS ||
                 p.id == IDC_LBL_BUTTON)
            f = fontSmall_;
        SendMessageW(control(p.id), WM_SETFONT, reinterpret_cast<WPARAM>(f), FALSE);
    }
    for (int id : {IDC_KEY_COMBO, IDC_BUTTON_COMBO}) {
        SendMessageW(control(id), CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), scale(24));
        SendMessageW(control(id), CB_SETITEMHEIGHT, 0, scale(22));
    }

    HWND list = control(IDC_LIST);
    ListView_SetColumnWidth(list, 0, scale(150));
    ListView_SetColumnWidth(list, 1, scale(118));
    ListView_SetColumnWidth(list, 2, LVSCW_AUTOSIZE_USEHEADER);

    InvalidateRect(hwnd_, nullptr, TRUE);
}

bool MainWindow::isOnBackground(int id) const {
    return id == IDC_TOGGLE_LABEL || id == IDC_TOGGLE || id == IDC_STATUS || id == IDC_RESTORE || id == IDC_SAVE;
}

bool MainWindow::isCheckbox(int id) const {
    return id == IDC_MOD_CTRL || id == IDC_MOD_SHIFT || id == IDC_MOD_ALT || id == IDC_MOD_WIN ||
           id == IDC_STARTUP || id == IDC_CLOSE_TO_TRAY;
}

bool MainWindow::isChecked(int id) const {
    auto it = checks_.find(id);
    return it != checks_.end() && it->second;
}

void MainWindow::setChecked(int id, bool checked) {
    checks_[id] = checked;
    InvalidateRect(control(id), nullptr, FALSE);
}

void MainWindow::updateTitle() {
    std::wstring title = std::wstring(kAppName) + L" // " + kOperatorName;
    if (dirty_) title += L"  • unsaved changes";
    SetWindowTextW(hwnd_, title.c_str());
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------
void MainWindow::paintHeader(HDC dc, int width) {
    // Measure the text first so the rain can stay out of its way.
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(dc, fontTitle_);
    const wchar_t* title = L"KeyToMouse";
    SIZE titleSize = {};
    GetTextExtentPoint32W(dc, title, static_cast<int>(wcslen(title)), &titleSize);
    int tx = scale(24), ty = scale(14);
    const wchar_t* tagline = L"> silent keystrokes // phantom clicks_";
    SelectObject(dc, fontSmall_);
    SIZE tagSize = {};
    GetTextExtentPoint32W(dc, tagline, static_cast<int>(wcslen(tagline)), &tagSize);
    std::wstring badge = kOperatorName;
    for (wchar_t& c : badge) c = static_cast<wchar_t>(towupper(c));
    SelectObject(dc, fontBadge_);
    SIZE badgeText = {};
    GetTextExtentPoint32W(dc, badge.c_str(), static_cast<int>(badge.size()), &badgeText);
    float bh = static_cast<float>(scale(26));
    float bx = static_cast<float>(tx + titleSize.cx + scale(16));
    float by = static_cast<float>(ty) + (static_cast<float>(titleSize.cy) - bh) / 2.0f + static_cast<float>(scale(2));
    float starArea = static_cast<float>(scale(24));
    float bw = starArea + static_cast<float>(badgeText.cx + scale(12));

    const int pad = scale(6);
    const RECT keepClear[] = {
        {tx - pad, ty, tx + titleSize.cx + pad, ty + titleSize.cy},
        {tx - pad, scale(58), tx + tagSize.cx + pad, scale(58) + tagSize.cy + scale(4)},
        {static_cast<LONG>(bx) - pad, static_cast<LONG>(by) - scale(18), static_cast<LONG>(bx + bw) + pad,
         static_cast<LONG>(by + bh) + pad},
        {scale(350), scale(24), width, scale(62)},  // toggle and its label
    };

    // Binary rain: deterministic, so it never flickers or costs CPU.
    SelectObject(dc, fontSmall_);
    unsigned seed = 0x5A1F0Bu;
    auto rnd = [&seed]() {
        seed = seed * 1103515245u + 12345u;
        return (seed >> 16) & 0x7FFF;
    };
    int col = scale(13), row = scale(13);
    int headerH = scale(kHeaderHeight);
    for (int x = scale(4); x < width; x += col) {
        int len = 2 + static_cast<int>(rnd() % 6);
        int start = -static_cast<int>(rnd() % 4) * row;
        for (int i = 0; i < len; ++i) {
            int y = start + i * row;
            if (y < 0 || y > headerH - row) continue;
            wchar_t ch = (rnd() % 2) ? L'1' : L'0';
            SetTextColor(dc, i == len - 1 ? kColorRainHead : kColorRain);
            RECT cell = {x, y, x + col, y + row};
            RECT tmp;
            bool blocked = false;
            for (const RECT& r : keepClear)
                if (IntersectRect(&tmp, &cell, &r)) blocked = true;
            if (!blocked) TextOutW(dc, x, y, &ch, 1);
        }
    }


    // Title.
    SelectObject(dc, fontTitle_);
    SetTextColor(dc, RGB(0, 90, 50));  // soft glow / shadow
    TextOutW(dc, tx + scale(2), ty + scale(2), title, static_cast<int>(wcslen(title)));
    SetTextColor(dc, kColorAccent);
    TextOutW(dc, tx, ty, title, static_cast<int>(wcslen(title)));

    // Tagline.
    SelectObject(dc, fontSmall_);
    SetTextColor(dc, kColorTextSecondary);
    TextOutW(dc, tx, scale(60), tagline, static_cast<int>(wcslen(tagline)));

    // Operator badge: [shuriken ZYPHOX] next to the title.
    SelectObject(dc, fontBadge_);
    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::RectF r(bx, by, bw, bh);
        Gdiplus::GraphicsPath path;
        addRoundRect(path, r, static_cast<float>(scale(4)));
        Gdiplus::SolidBrush fill(toGdip(RGB(0, 40, 22)));
        g.FillPath(&fill, &path);
        Gdiplus::Pen glow(toGdip(kColorAccent, 60), static_cast<float>(scale(4)));
        g.DrawPath(&glow, &path);
        Gdiplus::Pen pen(toGdip(kColorAccent), static_cast<float>(scale(1)));
        g.DrawPath(&pen, &path);
        drawShuriken(g, bx + starArea / 2.0f + static_cast<float>(scale(2)), by + bh / 2.0f,
                     static_cast<float>(scale(8)), kColorAccent, RGB(0, 40, 22));
    }
    SetTextColor(dc, kColorAccent);
    RECT br = {static_cast<LONG>(bx + starArea), static_cast<LONG>(by), static_cast<LONG>(bx + bw),
               static_cast<LONG>(by + bh)};
    DrawTextW(dc, badge.c_str(), static_cast<int>(badge.size()), &br, DT_SINGLELINE | DT_VCENTER | DT_LEFT);

    // Small caption above the badge.
    SelectObject(dc, fontSmall_);
    SetTextColor(dc, kColorTextSecondary);
    const wchar_t* op = L"operator";
    TextOutW(dc, static_cast<int>(bx), static_cast<int>(by) - scale(15), op, static_cast<int>(wcslen(op)));

    SelectObject(dc, oldFont);

    // Neon divider under the header.
    {
        Gdiplus::Graphics g(dc);
        Gdiplus::LinearGradientBrush line(
            Gdiplus::PointF(0.0f, 0.0f), Gdiplus::PointF(static_cast<float>(width), 0.0f), toGdip(kColorAccent, 200),
            toGdip(kColorAccent, 0));
        g.FillRectangle(&line, 0.0f, static_cast<float>(scale(84)), static_cast<float>(width),
                        static_cast<float>(std::max(1, scale(1))));
    }
}

void MainWindow::paint(HDC hdc) {
    RECT client;
    GetClientRect(hwnd_, &client);
    int w = client.right, h = client.bottom;
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);

    FillRect(mem, &client, brushBackground_);
    paintHeader(mem, w);
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::SolidBrush fill(toGdip(kColorCard));
        Gdiplus::Pen border(toGdip(kColorCardBorder), 1.0f);
        for (const CardRect& c : kCards) {
            Gdiplus::RectF r(static_cast<float>(scale(c.x)) + 0.5f, static_cast<float>(scale(c.y)) + 0.5f,
                             static_cast<float>(scale(c.w)) - 1.0f, static_cast<float>(scale(c.h)) - 1.0f);
            Gdiplus::GraphicsPath path;
            addRoundRect(path, r, static_cast<float>(scale(3)));
            g.FillPath(&fill, &path);
            g.DrawPath(&border, &path);
            drawCornerBrackets(g, r, static_cast<float>(scale(10)), static_cast<float>(std::max(1, scale(2))),
                               kColorAccentDim);
        }
        // Frame around the mapping list.
        Gdiplus::Pen listPen(toGdip(kColorCardBorder), 1.0f);
        g.DrawRectangle(&listPen, static_cast<float>(scale(kListFrame.x)) + 0.5f,
                        static_cast<float>(scale(kListFrame.y)) + 0.5f, static_cast<float>(scale(kListFrame.w)) - 1.0f,
                        static_cast<float>(scale(kListFrame.h)) - 1.0f);
    }

    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

void MainWindow::drawToggle(const DRAWITEMSTRUCT& dis) {
    RECT rc = dis.rcItem;
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    HDC mem = CreateCompatibleDC(dis.hDC);
    HBITMAP bmp = CreateCompatibleBitmap(dis.hDC, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    RECT local = {0, 0, w, h};
    FillRect(mem, &local, brushBackground_);
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float pillW = static_cast<float>(scale(40)), pillH = static_cast<float>(scale(20));
        float px = (w - pillW) / 2.0f, py = (h - pillH) / 2.0f;
        Gdiplus::RectF pill(px, py, pillW, pillH);
        Gdiplus::GraphicsPath path;
        addRoundRect(path, pill, pillH / 2.0f);
        bool pressed = (dis.itemState & ODS_SELECTED) != 0;
        if (enabled_) {
            Gdiplus::Pen glow(toGdip(kColorAccent, 70), static_cast<float>(scale(4)));
            g.DrawPath(&glow, &path);
            Gdiplus::SolidBrush b(toGdip(pressed ? kColorAccentDim : kColorAccent));
            g.FillPath(&b, &path);
        } else {
            Gdiplus::SolidBrush b(toGdip(kColorInput));
            g.FillPath(&b, &path);
            Gdiplus::Pen pen(toGdip(kColorMuted), static_cast<float>(scale(1)));
            g.DrawPath(&pen, &path);
        }
        float knob = static_cast<float>(scale(pressed ? 14 : 12));
        float kx = enabled_ ? px + pillW - knob - static_cast<float>(scale(4)) : px + static_cast<float>(scale(4));
        float ky = py + (pillH - knob) / 2.0f;
        Gdiplus::SolidBrush knobBrush(toGdip(enabled_ ? kColorBackground : kColorTextSecondary));
        g.FillEllipse(&knobBrush, kx, ky, knob, knob);
    }
    if ((dis.itemState & ODS_FOCUS) && !(dis.itemState & ODS_NOFOCUSRECT)) {
        RECT f = {1, 1, w - 1, h - 1};
        SetTextColor(mem, kColorAccent);
        SetBkColor(mem, kColorBackground);
        DrawFocusRect(mem, &f);
    }
    BitBlt(dis.hDC, rc.left, rc.top, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

void MainWindow::drawButton(const DRAWITEMSTRUCT& dis) {
    RECT rc = dis.rcItem;
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    int id = static_cast<int>(dis.CtlID);
    bool pressed = (dis.itemState & ODS_SELECTED) != 0;
    bool disabled = (dis.itemState & ODS_DISABLED) != 0;
    bool focused = (dis.itemState & ODS_FOCUS) != 0;
    bool primary = id == IDC_SAVE || id == IDC_ADD;

    HDC mem = CreateCompatibleDC(dis.hDC);
    HBITMAP bmp = CreateCompatibleBitmap(dis.hDC, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    RECT local = {0, 0, w, h};
    FillRect(mem, &local, isOnBackground(id) ? brushBackground_ : brushCard_);

    COLORREF fillColor, borderColor, textColor;
    if (disabled) {
        fillColor = kColorInput;
        borderColor = kColorCardBorder;
        textColor = kColorMuted;
    } else if (pressed) {
        fillColor = kColorAccent;
        borderColor = kColorAccent;
        textColor = kColorBackground;
    } else if (primary) {
        fillColor = RGB(0, 58, 33);
        borderColor = kColorAccent;
        textColor = kColorAccent;
    } else {
        fillColor = kColorInput;
        borderColor = focused ? kColorAccent : kColorAccentDim;
        textColor = kColorText;
    }
    if (id == IDC_DETECT && capturing_ && !pressed) {
        fillColor = RGB(58, 44, 0);
        borderColor = kColorWarning;
        textColor = kColorWarning;
    }
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        float inset = static_cast<float>(scale(2));
        Gdiplus::RectF r(inset, inset, static_cast<float>(w) - inset * 2.0f, static_cast<float>(h) - inset * 2.0f);
        Gdiplus::GraphicsPath path;
        addRoundRect(path, r, static_cast<float>(scale(3)));
        if (!disabled && (primary || focused)) {
            Gdiplus::Pen glow(toGdip(borderColor, 55), static_cast<float>(scale(4)));
            g.DrawPath(&glow, &path);
        }
        Gdiplus::SolidBrush b(toGdip(fillColor));
        g.FillPath(&b, &path);
        Gdiplus::Pen pen(toGdip(borderColor), static_cast<float>(std::max(1, scale(1))));
        g.DrawPath(&pen, &path);
    }
    std::wstring text = windowTextOf(dis.hwndItem);
    SetBkMode(mem, TRANSPARENT);
    SetTextColor(mem, textColor);
    HGDIOBJ oldFont = SelectObject(mem, primary ? fontBold_ : fontBody_);
    DrawTextW(mem, text.c_str(), static_cast<int>(text.size()), &local,
              DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(mem, oldFont);

    BitBlt(dis.hDC, rc.left, rc.top, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

void MainWindow::drawCheckbox(const DRAWITEMSTRUCT& dis) {
    RECT rc = dis.rcItem;
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    int id = static_cast<int>(dis.CtlID);
    bool checked = isChecked(id);
    bool focused = (dis.itemState & ODS_FOCUS) && !(dis.itemState & ODS_NOFOCUSRECT);

    HDC mem = CreateCompatibleDC(dis.hDC);
    HBITMAP bmp = CreateCompatibleBitmap(dis.hDC, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    RECT local = {0, 0, w, h};
    FillRect(mem, &local, brushCard_);

    int box = scale(16);
    float bx = static_cast<float>(scale(2)), by = static_cast<float>((h - box) / 2);
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::RectF r(bx, by, static_cast<float>(box), static_cast<float>(box));
        Gdiplus::GraphicsPath path;
        addRoundRect(path, r, static_cast<float>(scale(3)));
        if (checked) {
            Gdiplus::Pen glow(toGdip(kColorAccent, 60), static_cast<float>(scale(4)));
            g.DrawPath(&glow, &path);
            Gdiplus::SolidBrush b(toGdip(kColorAccent));
            g.FillPath(&b, &path);
            Gdiplus::Pen tick(toGdip(kColorBackground), static_cast<float>(scale(2)));
            tick.SetStartCap(Gdiplus::LineCapRound);
            tick.SetEndCap(Gdiplus::LineCapRound);
            float s = static_cast<float>(box);
            Gdiplus::PointF pts[3] = {Gdiplus::PointF(bx + s * 0.24f, by + s * 0.52f),
                                      Gdiplus::PointF(bx + s * 0.43f, by + s * 0.70f),
                                      Gdiplus::PointF(bx + s * 0.76f, by + s * 0.32f)};
            g.DrawLines(&tick, pts, 3);
        } else {
            Gdiplus::SolidBrush b(toGdip(kColorInput));
            g.FillPath(&b, &path);
            Gdiplus::Pen pen(toGdip(focused ? kColorAccent : kColorAccentDim), static_cast<float>(scale(1)));
            g.DrawPath(&pen, &path);
        }
    }
    std::wstring text = windowTextOf(dis.hwndItem);
    RECT tr = {static_cast<LONG>(bx) + box + scale(8), 0, w, h};
    SetBkMode(mem, TRANSPARENT);
    SetTextColor(mem, checked ? kColorText : kColorTextSecondary);
    HGDIOBJ oldFont = SelectObject(mem, fontBody_);
    RECT measured = tr;
    DrawTextW(mem, text.c_str(), static_cast<int>(text.size()), &measured,
              DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_CALCRECT);
    DrawTextW(mem, text.c_str(), static_cast<int>(text.size()), &tr, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    if (focused) {
        int textH = measured.bottom - measured.top;
        RECT fr = {tr.left - scale(2), (h - textH) / 2 - 1, std::min<LONG>(w, measured.right + scale(2)),
                   (h + textH) / 2 + 1};
        SetTextColor(mem, kColorAccent);
        SetBkColor(mem, kColorCard);
        DrawFocusRect(mem, &fr);
    }
    SelectObject(mem, oldFont);

    BitBlt(dis.hDC, rc.left, rc.top, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

void MainWindow::drawComboItem(const DRAWITEMSTRUCT& dis) {
    bool isField = (dis.itemState & ODS_COMBOBOXEDIT) != 0;
    bool selected = (dis.itemState & ODS_SELECTED) != 0;
    COLORREF bg = kColorInput, fg = kColorText;
    if (selected && !isField) {
        bg = kColorSelection;
        fg = kColorAccent;
    } else if (isField && (dis.itemState & ODS_FOCUS)) {
        fg = kColorAccent;
    }
    HBRUSH brush = CreateSolidBrush(bg);
    FillRect(dis.hDC, &dis.rcItem, brush);
    DeleteObject(brush);
    if (dis.itemID == static_cast<UINT>(-1)) return;

    int len = static_cast<int>(SendMessageW(dis.hwndItem, CB_GETLBTEXTLEN, dis.itemID, 0));
    if (len <= 0) return;
    std::wstring text(static_cast<size_t>(len) + 1, L'\0');
    SendMessageW(dis.hwndItem, CB_GETLBTEXT, dis.itemID, reinterpret_cast<LPARAM>(&text[0]));
    text.resize(static_cast<size_t>(len));
    if (isField) text = L"> " + text;

    RECT tr = dis.rcItem;
    tr.left += scale(6);
    SetBkMode(dis.hDC, TRANSPARENT);
    SetTextColor(dis.hDC, fg);
    HGDIOBJ oldFont = SelectObject(dis.hDC, fontBody_);
    DrawTextW(dis.hDC, text.c_str(), static_cast<int>(text.size()), &tr,
              DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(dis.hDC, oldFont);
}

void MainWindow::drawHeaderItem(const NMCUSTOMDRAW& cd) {
    RECT rc = cd.rc;
    HBRUSH bg = CreateSolidBrush(RGB(12, 26, 19));
    FillRect(cd.hdc, &rc, bg);
    DeleteObject(bg);
    RECT line = {rc.left, rc.bottom - 1, rc.right, rc.bottom};
    HBRUSH accent = CreateSolidBrush(kColorAccentDim);
    FillRect(cd.hdc, &line, accent);
    RECT sep = {rc.right - 1, rc.top + scale(5), rc.right, rc.bottom - scale(5)};
    HBRUSH sepBrush = CreateSolidBrush(kColorCardBorder);
    FillRect(cd.hdc, &sep, sepBrush);
    DeleteObject(sepBrush);
    DeleteObject(accent);

    wchar_t text[64] = {};
    HDITEMW item = {};
    item.mask = HDI_TEXT;
    item.pszText = text;
    item.cchTextMax = 63;
    Header_GetItem(cd.hdr.hwndFrom, static_cast<int>(cd.dwItemSpec), &item);
    RECT tr = rc;
    tr.left += scale(8);
    SetBkMode(cd.hdc, TRANSPARENT);
    SetTextColor(cd.hdc, kColorAccent);
    HGDIOBJ oldFont = SelectObject(cd.hdc, fontSmall_);
    DrawTextW(cd.hdc, text, -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    SelectObject(cd.hdc, oldFont);
}

LRESULT MainWindow::listCustomDraw(NMLVCUSTOMDRAW* cd) {
    switch (cd->nmcd.dwDrawStage) {
        case CDDS_PREPAINT: return CDRF_NOTIFYITEMDRAW;
        case CDDS_ITEMPREPAINT: {
            HWND list = control(IDC_LIST);
            int row = static_cast<int>(cd->nmcd.dwItemSpec);
            bool selected = (ListView_GetItemState(list, row, LVIS_SELECTED) & LVIS_SELECTED) != 0;
            cd->nmcd.uItemState &= ~(CDIS_SELECTED | CDIS_FOCUS);
            cd->clrTextBk = selected ? kColorSelection : kColorInput;
            cd->clrText = selected ? kColorAccent : kColorText;
            return CDRF_NEWFONT;
        }
        default: return CDRF_DODEFAULT;
    }
}

LRESULT CALLBACK MainWindow::listSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR,
                                              DWORD_PTR refData) {
    if (msg == WM_NOTIFY) {
        auto* hdr = reinterpret_cast<NMHDR*>(lParam);
        auto* self = reinterpret_cast<MainWindow*>(refData);
        if (self && hdr && hdr->code == NM_CUSTOMDRAW && hdr->hwndFrom == ListView_GetHeader(hwnd)) {
            auto* cd = reinterpret_cast<NMCUSTOMDRAW*>(lParam);
            switch (cd->dwDrawStage) {
                case CDDS_PREPAINT: return CDRF_NOTIFYITEMDRAW | CDRF_NOTIFYPOSTPAINT;
                case CDDS_ITEMPREPAINT: self->drawHeaderItem(*cd); return CDRF_SKIPDEFAULT;
                case CDDS_POSTPAINT: {
                    // Paint the empty area to the right of the last column.
                    HWND header = hdr->hwndFrom;
                    int count = Header_GetItemCount(header);
                    RECT client;
                    GetClientRect(header, &client);
                    RECT last = {0, 0, 0, 0};
                    if (count > 0) Header_GetItemRect(header, count - 1, &last);
                    if (last.right < client.right) {
                        RECT filler = {last.right, client.top, client.right, client.bottom};
                        HBRUSH bg = CreateSolidBrush(RGB(12, 26, 19));
                        FillRect(cd->hdc, &filler, bg);
                        DeleteObject(bg);
                    }
                    return CDRF_DODEFAULT;
                }
                default: return CDRF_DODEFAULT;
            }
        }
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

// ---------------------------------------------------------------------------
// State setters
// ---------------------------------------------------------------------------
void MainWindow::showAndActivate() {
    if (!hwnd_) return;
    if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
}

void MainWindow::hide() {
    if (!hwnd_) return;
    if (capturing_) {
        cb_->onCancelCapture();
        endCapture();
    }
    ShowWindow(hwnd_, SW_HIDE);
}

bool MainWindow::isVisible() const { return hwnd_ && IsWindowVisible(hwnd_); }

void MainWindow::setEnabledState(bool enabled) {
    enabled_ = enabled;
    SetWindowTextW(control(IDC_TOGGLE_LABEL), enabled ? L"remap: ARMED" : L"remap: OFF");
    SetWindowTextW(control(IDC_TOGGLE), enabled ? L"Disable remapping" : L"Enable remapping");
    InvalidateRect(control(IDC_TOGGLE), nullptr, FALSE);
    RECT rc;
    GetWindowRect(control(IDC_TOGGLE_LABEL), &rc);
    MapWindowPoints(nullptr, hwnd_, reinterpret_cast<POINT*>(&rc), 2);
    InvalidateRect(hwnd_, &rc, TRUE);
}

void MainWindow::setMappings(const std::vector<Mapping>& mappings) {
    HWND list = control(IDC_LIST);
    int selected = ListView_GetNextItem(list, -1, LVNI_SELECTED);
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(list);
    for (size_t i = 0; i < mappings.size(); ++i) {
        std::wstring key = mappingKeyText(mappings[i]);
        std::wstring mods = mappingModsText(mappings[i]);
        std::wstring button = toWide(mouseButtonLabel(mappings[i].button));
        LVITEMW item = {};
        item.mask = LVIF_TEXT;
        item.iItem = static_cast<int>(i);
        item.pszText = &key[0];
        int row = ListView_InsertItem(list, &item);
        ListView_SetItemText(list, row, 1, &mods[0]);
        ListView_SetItemText(list, row, 2, &button[0]);
    }
    mappingCount_ = mappings.size();
    if (selected >= static_cast<int>(mappingCount_)) selected = static_cast<int>(mappingCount_) - 1;
    if (selected >= 0)
        ListView_SetItemState(list, selected, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, nullptr, TRUE);
    updateRemoveButton();
}

void MainWindow::setStartup(bool enabled) { setChecked(IDC_STARTUP, enabled); }
void MainWindow::setCloseToTray(bool enabled) { setChecked(IDC_CLOSE_TO_TRAY, enabled); }

void MainWindow::setStatus(const std::wstring& text, StatusKind kind) {
    statusKind_ = kind;
    HWND status = control(IDC_STATUS);
    SetWindowTextW(status, text.c_str());
    RECT rc;
    GetWindowRect(status, &rc);
    MapWindowPoints(nullptr, hwnd_, reinterpret_cast<POINT*>(&rc), 2);
    InvalidateRect(hwnd_, &rc, TRUE);
}

void MainWindow::setDirty(bool dirty) {
    dirty_ = dirty;
    updateTitle();
}

void MainWindow::setHookAvailable(bool available) {
    hookAvailable_ = available;
    EnableWindow(control(IDC_DETECT), available);
    if (!available && capturing_) endCapture();
}

bool MainWindow::preTranslate(MSG& msg) {
    if (!hwnd_ || !IsWindowVisible(hwnd_)) return false;
    return IsDialogMessageW(hwnd_, &msg) != FALSE;
}

void MainWindow::selectKey(uint16_t vk) {
    HWND combo = control(IDC_KEY_COMBO);
    int count = static_cast<int>(SendMessageW(combo, CB_GETCOUNT, 0, 0));
    for (int i = 0; i < count; ++i) {
        if (static_cast<uint16_t>(SendMessageW(combo, CB_GETITEMDATA, i, 0)) == vk) {
            SendMessageW(combo, CB_SETCURSEL, i, 0);
            return;
        }
    }
    // Key not in the table: add it so any key the keyboard produces can be used.
    int idx = static_cast<int>(
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(toWide(keyLabel(vk)).c_str())));
    SendMessageW(combo, CB_SETITEMDATA, idx, vk);
    SendMessageW(combo, CB_SETCURSEL, idx, 0);
}

void MainWindow::updateRemoveButton() {
    int sel = ListView_GetNextItem(control(IDC_LIST), -1, LVNI_SELECTED);
    EnableWindow(control(IDC_REMOVE), sel >= 0);
}

void MainWindow::startCapture() {
    if (capturing_ || !hookAvailable_) return;
    capturing_ = true;
    SetWindowTextW(control(IDC_DETECT), L"Press a key… [Esc]");
    InvalidateRect(control(IDC_DETECT), nullptr, FALSE);
    setStatus(L"> listening for a keystroke…", StatusKind::Info);
    cb_->onBeginCapture();
    SetTimer(hwnd_, kCaptureTimer, kCaptureTimeoutMs, nullptr);
}

void MainWindow::endCapture() {
    capturing_ = false;
    KillTimer(hwnd_, kCaptureTimer);
    SetWindowTextW(control(IDC_DETECT), L"Detect key…");
    InvalidateRect(control(IDC_DETECT), nullptr, FALSE);
}

void MainWindow::onKeyCaptured(UINT vk) {
    if (!capturing_) return;
    endCapture();
    if (vk == 0x1B /* VK_ESCAPE */) {
        setStatus(L"> detection aborted. (to map Esc, pick it from the list)", StatusKind::Info);
        return;
    }
    selectKey(static_cast<uint16_t>(vk));
    setStatus(L"> intercepted: " + toWide(keyLabel(static_cast<uint16_t>(vk))) +
                  L". pick a mouse button, then Add mapping.",
              StatusKind::Success);
    SetFocus(control(IDC_BUTTON_COMBO));
}

void MainWindow::onAdd() {
    HWND keyCombo = control(IDC_KEY_COMBO);
    HWND buttonCombo = control(IDC_BUTTON_COMBO);
    int keyIdx = static_cast<int>(SendMessageW(keyCombo, CB_GETCURSEL, 0, 0));
    int btnIdx = static_cast<int>(SendMessageW(buttonCombo, CB_GETCURSEL, 0, 0));
    if (keyIdx < 0 || btnIdx < 0) {
        setStatus(L"! select a keyboard key and a mouse button first.", StatusKind::Warning);
        return;
    }
    Mapping m;
    m.vk = static_cast<uint16_t>(SendMessageW(keyCombo, CB_GETITEMDATA, keyIdx, 0));
    m.button = static_cast<MouseButton>(SendMessageW(buttonCombo, CB_GETITEMDATA, btnIdx, 0));
    m.modifiers = 0;
    if (isChecked(IDC_MOD_CTRL)) m.modifiers |= Mod::Ctrl;
    if (isChecked(IDC_MOD_SHIFT)) m.modifiers |= Mod::Shift;
    if (isChecked(IDC_MOD_ALT)) m.modifiers |= Mod::Alt;
    if (isChecked(IDC_MOD_WIN)) m.modifiers |= Mod::Win;

    std::wstring error;
    if (!cb_->onAddMapping(m, error)) {
        setStatus(error, StatusKind::Warning);
        return;
    }
    HWND list = control(IDC_LIST);
    int last = ListView_GetItemCount(list) - 1;
    if (last >= 0) {
        ListView_SetItemState(list, -1, 0, LVIS_SELECTED);
        ListView_SetItemState(list, last, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(list, last, FALSE);
    }
    updateRemoveButton();
}

void MainWindow::onRemoveSelected() {
    int sel = ListView_GetNextItem(control(IDC_LIST), -1, LVNI_SELECTED);
    if (sel < 0) return;
    cb_->onRemoveMapping(static_cast<size_t>(sel));
}

void MainWindow::onCommand(int id, int code) {
    // Owner-drawn buttons report a fast second click as BN_DOUBLECLICKED.
    bool clicked = code == BN_CLICKED || code == BN_DOUBLECLICKED;
    if (isCheckbox(id)) {
        if (!clicked) return;
        setChecked(id, !isChecked(id));
        if (id == IDC_STARTUP) cb_->onStartupChanged(isChecked(id));
        else if (id == IDC_CLOSE_TO_TRAY) cb_->onCloseToTrayChanged(isChecked(id));
        return;
    }
    switch (id) {
        case IDC_TOGGLE:
            if (clicked) cb_->onToggleEnabled();
            break;
        case IDC_TOGGLE_LABEL:
            if (code == STN_CLICKED || code == STN_DBLCLK) cb_->onToggleEnabled();
            break;
        case IDC_DETECT:
            if (clicked) {
                if (capturing_) {
                    cb_->onCancelCapture();
                    endCapture();
                    setStatus(L"> detection aborted.", StatusKind::Info);
                } else {
                    startCapture();
                }
            }
            break;
        case IDC_ADD:
            if (clicked) onAdd();
            break;
        case IDC_REMOVE:
            if (clicked) onRemoveSelected();
            break;
        case IDC_SAVE:
            if (clicked) cb_->onSave();
            break;
        case IDC_RESTORE:
            if (clicked) cb_->onRestoreDefaults();
            break;
        default: break;
    }
}

// ---------------------------------------------------------------------------
// Window procedure
// ---------------------------------------------------------------------------
LRESULT CALLBACK MainWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    MainWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<MainWindow*>(cs->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
    return self->handle(msg, wParam, lParam);
}

LRESULT MainWindow::handle(UINT msg, WPARAM wParam, LPARAM lParam) {
    if (cb_ && msg != WM_NCCREATE && msg != WM_CREATE) {
        LRESULT result = 0;
        if (cb_->onWindowMessage(hwnd_, msg, wParam, lParam, result)) return result;
    }

    switch (msg) {
        case WM_ERASEBKGND: return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd_, &ps);
            paint(hdc);
            EndPaint(hwnd_, &ps);
            return 0;
        }

        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            int id = GetDlgCtrlID(reinterpret_cast<HWND>(lParam));
            bool bg = isOnBackground(id);
            SetBkColor(dc, bg ? kColorBackground : kColorCard);
            COLORREF text = kColorText;
            if (id == IDC_HDR_ADD || id == IDC_HDR_LIST) text = kColorAccent;
            else if (id == IDC_TOGGLE_LABEL) text = enabled_ ? kColorAccent : kColorTextSecondary;
            else if (id == IDC_HINT || id == IDC_LBL_KEY || id == IDC_LBL_MODS || id == IDC_LBL_BUTTON)
                text = kColorTextSecondary;
            else if (id == IDC_STATUS) {
                switch (statusKind_) {
                    case StatusKind::Success: text = kColorAccent; break;
                    case StatusKind::Warning: text = kColorWarning; break;
                    case StatusKind::Error: text = kColorError; break;
                    default: text = kColorTextSecondary; break;
                }
            }
            SetTextColor(dc, text);
            return reinterpret_cast<LRESULT>(bg ? brushBackground_ : brushCard_);
        }

        case WM_CTLCOLORLISTBOX: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkColor(dc, kColorInput);
            SetTextColor(dc, kColorText);
            return reinterpret_cast<LRESULT>(brushInput_);
        }

        case WM_CTLCOLORBTN: {
            int id = GetDlgCtrlID(reinterpret_cast<HWND>(lParam));
            return reinterpret_cast<LRESULT>(isOnBackground(id) ? brushBackground_ : brushCard_);
        }

        case WM_MEASUREITEM: {
            auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            if (mis && mis->CtlType == ODT_COMBOBOX) {
                mis->itemHeight = static_cast<UINT>(mis->itemID == static_cast<UINT>(-1) ? scale(24) : scale(22));
                return TRUE;
            }
            break;
        }

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (!dis) break;
            if (dis->CtlType == ODT_COMBOBOX) {
                drawComboItem(*dis);
                return TRUE;
            }
            if (dis->CtlType == ODT_BUTTON) {
                int id = static_cast<int>(dis->CtlID);
                if (id == IDC_TOGGLE) drawToggle(*dis);
                else if (isCheckbox(id)) drawCheckbox(*dis);
                else drawButton(*dis);
                return TRUE;
            }
            break;
        }

        case WM_COMMAND:
            onCommand(LOWORD(wParam), HIWORD(wParam));
            return 0;

        case WM_NOTIFY: {
            auto* hdr = reinterpret_cast<NMHDR*>(lParam);
            if (hdr && hdr->idFrom == IDC_LIST) {
                if (hdr->code == NM_CUSTOMDRAW) {
                    return listCustomDraw(reinterpret_cast<NMLVCUSTOMDRAW*>(lParam));
                } else if (hdr->code == LVN_ITEMCHANGED) {
                    updateRemoveButton();
                } else if (hdr->code == LVN_KEYDOWN) {
                    auto* kd = reinterpret_cast<NMLVKEYDOWN*>(lParam);
                    if (kd->wVKey == VK_DELETE) onRemoveSelected();
                }
            }
            break;
        }

        case WM_KTM_KEY_CAPTURED:
            onKeyCaptured(static_cast<UINT>(wParam));
            return 0;

        case WM_TIMER:
            if (wParam == kCaptureTimer) {
                if (capturing_) {
                    cb_->onCancelCapture();
                    endCapture();
                    setStatus(L"> no keystroke detected. detection aborted.", StatusKind::Info);
                }
                return 0;
            }
            break;

        case WM_DPICHANGED: {
            dpi_ = HIWORD(wParam);
            auto* suggested = reinterpret_cast<RECT*>(lParam);
            SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                         suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
            createFonts();
            layout();
            return 0;
        }

        case WM_SYSCOMMAND:
            if ((wParam & 0xFFF0) == SC_MINIMIZE) {
                cb_->onMinimizeRequested();
                return 0;
            }
            break;

        case WM_CLOSE:
            cb_->onCloseRequested();
            return 0;

        default: break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}
