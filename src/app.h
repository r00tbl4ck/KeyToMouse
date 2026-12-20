// app.h - application controller: owns the configuration, the keyboard hook,
// the tray icon and the settings window, and implements their interplay.
#pragma once

#include <string>

#include "config.h"
#include "config_manager.h"
#include "gui.h"
#include "keyboard_hook.h"
#include "tray_manager.h"

struct CommandLineOptions {
    bool minimized = false;    // --minimized: start hidden in the tray
    std::wstring configPath;   // --config <path>: use a specific config file
};

CommandLineOptions parseCommandLine(const wchar_t* cmdLine);

class App : public GuiCallbacks {
public:
    explicit App(const CommandLineOptions& options);
    ~App() override;

    // Creates everything and runs the message loop. Returns the exit code.
    int run(HINSTANCE instance);

    // GuiCallbacks
    void onToggleEnabled() override;
    bool onAddMapping(const Mapping& mapping, std::wstring& error) override;
    void onRemoveMapping(size_t index) override;
    void onSave() override;
    void onRestoreDefaults() override;
    void onStartupChanged(bool enabled) override;
    void onCloseToTrayChanged(bool enabled) override;
    void onBeginCapture() override;
    void onCancelCapture() override;
    void onCloseRequested() override;
    void onMinimizeRequested() override;
    bool onWindowMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& result) override;

private:
    void loadIcons(HINSTANCE instance);
    void applyConfigToUi();
    void setEnabled(bool enabled);
    void updateDirty();
    bool saveNow(std::wstring& error);
    void hideToTray();
    void requestExit(bool askToSave);
    void shutdown();
    void reconcileStartupEntry();

    CommandLineOptions options_;
    ConfigManager configManager_;
    Config config_;
    Config saved_;  // what is on disk; used for "unsaved changes"

    KeyboardHook hook_;
    TrayManager tray_;
    MainWindow window_;

    HICON iconLarge_ = nullptr;
    HICON iconSmall_ = nullptr;
    HICON iconTrayOn_ = nullptr;
    HICON iconTrayOff_ = nullptr;

    UINT msgTaskbarCreated_ = 0;
    UINT msgShowWindow_ = 0;
    bool hookOk_ = false;
    bool shuttingDown_ = false;
    bool sessionNotifications_ = false;
};
