#include "app.h"

#include <commctrl.h>
#include <shellapi.h>
#include <wtsapi32.h>

#include "key_names.h"
#include "mouse_simulator.h"
#include "resource.h"
#include "startup_manager.h"

namespace {

constexpr UINT_PTR kHookRetryTimer = 100;
constexpr UINT kHookRetryMs = 5000;

std::wstring hookErrorText(DWORD code) {
    return L"! keyboard hook injection failed (error " + std::to_wstring(code) + L"). retrying…";
}

}  // namespace

CommandLineOptions parseCommandLine(const wchar_t* cmdLine) {
    CommandLineOptions opts;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(cmdLine && *cmdLine ? cmdLine : L"", &argc);
    if (!argv) return opts;
    // CommandLineToArgvW("") returns the exe path as argv[0]; GetCommandLineW
    // style input also starts with it. Skip anything that is not an option.
    for (int i = 0; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"--minimized" || a == L"/minimized" || a == L"-m") {
            opts.minimized = true;
        } else if ((a == L"--config" || a == L"/config") && i + 1 < argc) {
            opts.configPath = argv[++i];
        }
    }
    LocalFree(argv);
    return opts;
}

App::App(const CommandLineOptions& options)
    : options_(options),
      configManager_(options.configPath.empty() ? ConfigManager::defaultPath() : options.configPath) {}

App::~App() { shutdown(); }

void App::loadIcons(HINSTANCE instance) {
    auto load = [instance](int id, int cx, int cy) {
        HICON icon = nullptr;
        if (FAILED(LoadIconWithScaleDown(instance, MAKEINTRESOURCEW(id), cx, cy, &icon)) || !icon)
            icon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(id), IMAGE_ICON, cx, cy, LR_DEFAULTCOLOR));
        return icon;
    };
    int big = GetSystemMetrics(SM_CXICON), small = GetSystemMetrics(SM_CXSMICON);
    iconLarge_ = load(IDI_APP, big, big);
    iconSmall_ = load(IDI_APP, small, small);
    iconTrayOn_ = load(IDI_APP, small, small);
    iconTrayOff_ = load(IDI_APP_OFF, small, small);
    if (!iconLarge_) iconLarge_ = LoadIconW(nullptr, IDI_APPLICATION);
    if (!iconSmall_) iconSmall_ = LoadIconW(nullptr, IDI_APPLICATION);
    if (!iconTrayOn_) iconTrayOn_ = iconSmall_;
    if (!iconTrayOff_) iconTrayOff_ = iconSmall_;
}

int App::run(HINSTANCE instance) {
    msgTaskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");
    msgShowWindow_ = RegisterWindowMessageW(L"KeyToMouse.ShowWindow");

    // Settings.
    std::wstring loadMessage;
    ConfigManager::LoadResult loadResult = configManager_.load(config_, loadMessage);
    saved_ = config_;
    if (loadResult == ConfigManager::LoadResult::Corrupt) saved_ = Config();  // force "unsaved" so the user re-saves

    loadIcons(instance);
    if (!window_.create(instance, this, iconLarge_, iconSmall_)) {
        MessageBoxW(nullptr, L"KeyToMouse could not create its main window.", kAppName, MB_ICONERROR | MB_OK);
        return 1;
    }
    HWND hwnd = window_.hwnd();

    // Allow Explorer's TaskbarCreated broadcast through UIPI if we are ever elevated.
    ChangeWindowMessageFilterEx(hwnd, msgTaskbarCreated_, MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(hwnd, msgShowWindow_, MSGFLT_ALLOW, nullptr);

    sessionNotifications_ = WTSRegisterSessionNotification(hwnd, NOTIFY_FOR_THIS_SESSION) != FALSE;

    applyConfigToUi();
    tray_.create(hwnd, iconTrayOn_, iconTrayOff_, config_.enabled);

    DWORD hookError = 0;
    hookOk_ = hook_.start(hwnd, config_.mappings, config_.enabled, config_.ignoreInjectedKeys, &hookError);
    window_.setHookAvailable(hookOk_);
    if (!hookOk_) {
        window_.setStatus(hookErrorText(hookError), StatusKind::Error);
        SetTimer(hwnd, kHookRetryTimer, kHookRetryMs, nullptr);
    } else if (!loadMessage.empty()) {
        window_.setStatus(loadMessage, StatusKind::Warning);
    } else if (loadResult == ConfigManager::LoadResult::NotFound) {
        window_.setStatus(std::wstring(L"> welcome, ") + kOperatorName + L". F8 is wired to middle click.", StatusKind::Info);
    } else {
        window_.setStatus(config_.enabled ? L"> ready. remap armed." : L"> ready. remap disarmed.",
                          StatusKind::Info);
    }

    reconcileStartupEntry();
    updateDirty();

    bool showWindow = !options_.minimized || loadResult != ConfigManager::LoadResult::Loaded || !loadMessage.empty();
    if (showWindow) window_.showAndActivate();

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (window_.preTranslate(msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    shutdown();
    return static_cast<int>(msg.wParam);
}

void App::applyConfigToUi() {
    window_.setEnabledState(config_.enabled);
    window_.setMappings(config_.mappings);
    window_.setStartup(config_.startWithWindows);
    window_.setCloseToTray(config_.closeToTray);
    tray_.setEnabled(config_.enabled);
}

void App::reconcileStartupEntry() {
    // Keep the Run entry consistent with the saved preference; this also
    // repairs the entry if the executable was moved.
    std::wstring error;
    std::wstring cmd = startup::commandLine(options_.configPath);
    if (saved_.startWithWindows) {
        if (!startup::isRegisteredAs(cmd)) startup::enable(cmd, error);
    } else if (startup::isRegistered()) {
        startup::disable(error);
    }
}

void App::updateDirty() { window_.setDirty(serializeConfig(config_) != serializeConfig(saved_)); }

void App::setEnabled(bool enabled) {
    config_.enabled = enabled;
    hook_.setEnabled(enabled);  // disabling releases any held button
    tray_.setEnabled(enabled);
    window_.setEnabledState(enabled);
    window_.setStatus(enabled ? L"> remap armed." : L"> remap disarmed. keys run clean.",
                      StatusKind::Info);
    updateDirty();
}

void App::onToggleEnabled() { setEnabled(!config_.enabled); }

bool App::onAddMapping(const Mapping& mapping, std::wstring& error) {
    if (mapping.vk == 0 || mapping.button == MouseButton::None) {
        error = L"! select a keyboard key and a mouse button first.";
        return false;
    }
    for (const Mapping& m : config_.mappings) {
        if (m.sameTrigger(mapping)) {
            std::string mods = modifiersToString(m.modifiers);
            error = L"! " + toWide(mods.empty() ? keyLabel(m.vk) : mods + " + " + keyLabel(m.vk)) +
                    L" is already wired to " + toWide(mouseButtonLabel(m.button)) + L". Remove it first.";
            return false;
        }
    }
    config_.mappings.push_back(mapping);
    hook_.setMappings(config_.mappings);
    window_.setMappings(config_.mappings);
    std::string mods = modifiersToString(mapping.modifiers);
    window_.setStatus(L"+ wired: " + toWide(mods.empty() ? keyLabel(mapping.vk) : mods + " + " + keyLabel(mapping.vk)) +
                          L" → " + toWide(mouseButtonLabel(mapping.button)) + L".",
                      StatusKind::Success);
    updateDirty();
    return true;
}

void App::onRemoveMapping(size_t index) {
    if (index >= config_.mappings.size()) return;
    Mapping removed = config_.mappings[index];
    config_.mappings.erase(config_.mappings.begin() + static_cast<std::ptrdiff_t>(index));
    hook_.setMappings(config_.mappings);
    window_.setMappings(config_.mappings);
    window_.setStatus(L"- unwired " + toWide(keyLabel(removed.vk)) + L".", StatusKind::Info);
    updateDirty();
}

bool App::saveNow(std::wstring& error) {
    if (!configManager_.save(config_, error)) return false;
    std::wstring cmd = startup::commandLine(options_.configPath);
    bool ok = config_.startWithWindows ? startup::enable(cmd, error) : startup::disable(error);
    saved_ = config_;
    updateDirty();
    return ok;
}

void App::onSave() {
    std::wstring error;
    if (saveNow(error)) window_.setStatus(L"> config written to disk.", StatusKind::Success);
    else window_.setStatus(error, StatusKind::Error);
}

void App::onRestoreDefaults() {
    int answer = MessageBoxW(window_.hwnd(),
                             L"Replace all mappings and options with the defaults?\n\n"
                             L"F8 will be mapped to the middle mouse button and remapping will be enabled.",
                             L"Restore defaults", MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2);
    if (answer != IDYES) return;
    bool noticeShown = config_.trayNoticeShown;
    bool ignoreInjected = config_.ignoreInjectedKeys;
    config_ = Config::defaults();
    config_.trayNoticeShown = noticeShown;
    config_.ignoreInjectedKeys = ignoreInjected;
    hook_.setMappings(config_.mappings);
    hook_.setEnabled(config_.enabled);
    applyConfigToUi();
    window_.setStatus(L"> defaults restored. Save settings to keep them.", StatusKind::Info);
    updateDirty();
}

void App::onStartupChanged(bool enabled) {
    config_.startWithWindows = enabled;
    window_.setStatus(enabled ? L"> boot persistence on (after Save)."
                              : L"> boot persistence off (after Save).",
                      StatusKind::Info);
    updateDirty();
}

void App::onCloseToTrayChanged(bool enabled) {
    config_.closeToTray = enabled;
    updateDirty();
}

void App::onBeginCapture() { hook_.beginCapture(); }
void App::onCancelCapture() { hook_.cancelCapture(); }

void App::hideToTray() {
    window_.hide();
    if (!config_.trayNoticeShown) {
        tray_.showBalloon(L"Gone dark \u2013 still watching",
                          L"Your mappings stay armed. Right-click the tray icon to disarm or exit.");
        // Persist only this flag, without saving other pending changes.
        config_.trayNoticeShown = true;
        Config onDisk = saved_;
        onDisk.trayNoticeShown = true;
        std::wstring error;
        if (configManager_.save(onDisk, error)) saved_ = onDisk;
        updateDirty();
    }
}

void App::onCloseRequested() {
    if (config_.closeToTray) hideToTray();
    else requestExit(true);
}

void App::onMinimizeRequested() { hideToTray(); }

void App::requestExit(bool askToSave) {
    if (shuttingDown_) return;
    if (askToSave && serializeConfig(config_) != serializeConfig(saved_)) {
        int answer = MessageBoxW(window_.hwnd(), L"You have unsaved changes. Save them before exiting?", kAppName,
                                 MB_ICONQUESTION | MB_YESNOCANCEL | MB_SETFOREGROUND);
        if (answer == IDCANCEL) return;
        if (answer == IDYES) {
            std::wstring error;
            if (!saveNow(error)) {
                window_.showAndActivate();
                window_.setStatus(error, StatusKind::Error);
                return;
            }
        }
    }
    shutdown();
    PostQuitMessage(0);
}

void App::shutdown() {
    if (shuttingDown_) return;
    shuttingDown_ = true;
    // Stop the hook first: it releases every simulated mouse button.
    hook_.stop();
    MouseSimulator::releaseAll();
    tray_.destroy();
    if (window_.hwnd()) {
        KillTimer(window_.hwnd(), kHookRetryTimer);
        if (sessionNotifications_) WTSUnRegisterSessionNotification(window_.hwnd());
        sessionNotifications_ = false;
    }
    window_.destroy();
}

bool App::onWindowMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& result) {
    if (msgTaskbarCreated_ && msg == msgTaskbarCreated_) {
        tray_.recreate();
        result = 0;
        return true;
    }
    if (msgShowWindow_ && msg == msgShowWindow_) {
        window_.showAndActivate();
        result = 0;
        return true;
    }

    switch (msg) {
        case WM_KTM_TRAY:
            if (tray_.handleCallback(wParam, lParam)) window_.showAndActivate();
            result = 0;
            return true;

        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case ID_TRAY_TOGGLE: onToggleEnabled(); result = 0; return true;
                case ID_TRAY_OPEN: window_.showAndActivate(); result = 0; return true;
                case ID_TRAY_EXIT: requestExit(true); result = 0; return true;
                default: return false;
            }

        case WM_KTM_HOOK_STATUS: {
            bool installed = wParam != 0;
            if (installed) {
                KillTimer(hwnd, kHookRetryTimer);
                if (!hookOk_) window_.setStatus(L"> hook re-established. remap online.", StatusKind::Success);
            } else {
                window_.setStatus(hookErrorText(static_cast<DWORD>(lParam)), StatusKind::Error);
                SetTimer(hwnd, kHookRetryTimer, kHookRetryMs, nullptr);
            }
            hookOk_ = installed;
            window_.setHookAvailable(installed);
            result = 0;
            return true;
        }

        case WM_TIMER:
            if (wParam == kHookRetryTimer) {
                hook_.reinstall();
                result = 0;
                return true;
            }
            return false;

        case WM_WTSSESSION_CHANGE:
            switch (wParam) {
                case WTS_SESSION_LOCK:
                case WTS_CONSOLE_DISCONNECT:
                case WTS_REMOTE_DISCONNECT:
                    // Key-up events are not delivered to us on the secure
                    // desktop: release now so nothing stays pressed.
                    hook_.releaseAll();
                    break;
                case WTS_SESSION_UNLOCK:
                case WTS_CONSOLE_CONNECT:
                case WTS_REMOTE_CONNECT:
                    hook_.reinstall();
                    break;
                default: break;
            }
            result = 0;
            return true;

        case WM_POWERBROADCAST:
            if (wParam == PBT_APMSUSPEND) hook_.releaseAll();
            else if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND) hook_.reinstall();
            result = TRUE;
            return true;

        case WM_QUERYENDSESSION:
            result = TRUE;
            return true;

        case WM_ENDSESSION:
            if (wParam) shutdown();  // Windows is logging off or shutting down
            result = 0;
            return true;

        default: return false;
    }
}
