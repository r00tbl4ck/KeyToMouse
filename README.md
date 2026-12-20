# KeyToMouse // Zyphox edition

![KeyToMouse settings window](screenshot.png)

A lightweight Windows 11 app that turns keyboard keys into mouse buttons system-wide.

By default **F8 acts as the middle mouse button** (wheel click). Pressing F8 presses the
middle button, and releasing F8 releases it. This works in browsers, games, File
Explorer and Windows itself. You can also map keys to the left, right, 4th (Back) and
5th (Forward) mouse buttons.

- Native C++17 / Win32. No frameworks and no runtime to install. One ~600 KB `.exe`.
- Runs as a normal user, with no administrator rights.
- It uses no CPU while idle and has a small memory footprint. It never polls: it only reacts to key events.

---

### Theme

The window is styled as a dark "ninja hacker" terminal:
- near-black panels with neon-green accents and HUD corner brackets
- monospace type: Cascadia Mono, falling back to Consolas
- a static binary-rain header
- an **operator: ZYPHOX** badge with a shuriken

The operator name also appears in the window title (`KeyToMouse // Zyphox`) and in
the tray tooltip. The tray and app icon is a neon mouse wearing a ninja mask and
headband; it turns grey when remapping is off. To change the name, edit
`kOperatorName` in `src/gui.h` and the tooltip in `src/tray_manager.cpp`.

## Installation

1. Copy `dist\KeyToMouse.exe` anywhere you like, for example
   `%LOCALAPPDATA%\Programs\KeyToMouse\KeyToMouse.exe`.
2. Double-click it. The settings window opens and a mouse icon appears in the
   system tray. (If the icon is hidden, click the **^** arrow next to the clock.)
3. Optional: tick **Launch KeyToMouse when Windows starts** and click **Save settings**.

Windows SmartScreen may warn the first time because the executable is not code-signed.
Click **More info → Run anyway**.

To uninstall, untick the startup option and save (or delete the `KeyToMouse` value
under `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`). Then exit the app and
delete the `.exe` and `%APPDATA%\KeyToMouse`.

## Usage

| Control | What it does |
|---|---|
| **Remapping on/off** toggle | Turns all mappings on or off instantly. Turning it off releases any held button. |
| **Keyboard key** | Pick a key from the list, or click **Detect key…** and press the key you want. Esc cancels detection, so to map Esc itself, pick it from the list. |
| **Modifiers** | Optional. Ctrl/Shift/Alt/Win that must be held for the mapping to trigger, e.g. Ctrl + F9 → Back. |
| **Mouse button** | Middle, Left, Right, Button 4 (Back) or Button 5 (Forward). |
| **Add mapping** / **Remove mapping** | Edit the list. **Delete** also removes the selected row. |
| **Save settings** | Writes the configuration file and applies the startup option. |
| **Restore defaults** | Goes back to F8 → middle click with remapping enabled. Click Save to keep it. |

Changes take effect immediately. **Save settings** makes them permanent. The title
bar shows *unsaved changes* until you save, and exiting asks whether to save.

**Tray icon.** Left-click opens the settings window. Right-click shows **Enable
remapping**, **Open settings** and **Exit**. The icon turns grey while remapping is off.
Closing or minimizing the window keeps KeyToMouse running in the tray. You can turn
that off with *Keep running in the system tray when the window is closed*.

### How keys behave

- **Hold = hold.** The mouse button stays pressed for as long as the key is held, so you
  can drag, pan with the middle button, or auto-scroll. Keyboard auto-repeat is
  swallowed, so you never get a burst of extra clicks.
- A mapped key is **consumed**: applications don't see F8 while it is mapped. Unmapped
  keys are never touched.
- **Modifiers combine naturally.** A mapping without modifiers also fires while
  Ctrl/Shift/Alt is held, and the modifier still reaches the application. Ctrl + F8
  therefore becomes Ctrl + middle click, which opens a link in a background tab. If one
  mapping requires modifiers and another for the same key doesn't, the more specific
  one wins: F8 → middle and Ctrl + F8 → right can coexist.
- You can release the modifier and the key in any order. The button is always released
  together with the key that pressed it.
- Two keys mapped to the same button act like one button held by two fingers. It is
  released when the last key goes up.
- If Windows has *Switch primary and secondary buttons* turned on, "Left click" still
  means the primary button.

### Safety and reliability

- **No stuck buttons.** Every simulated button is released when you:
  - release the key
  - disable remapping
  - exit the app
  - lock the PC (Win + L) or switch user
  - put the PC to sleep
  - log off or shut down

  If the process crashes, the crash handler releases them too. If the key is still
  held when you disable or exit, its key-up is swallowed, so applications never see an
  orphan key release.
- **No feedback loops.** Every event KeyToMouse sends carries a private signature and is
  ignored by its own hook. Keys synthesized by other software are ignored by default
  (`ignoreInjectedKeys`).
- **Robust hook.** The low-level keyboard hook runs on its own high-priority thread
  with a minimal callback, so a busy window can never make Windows drop it. If
  installing the hook fails, the window shows the error and retries every 5 seconds.
  The hook is also re-installed after unlock and resume.
- **Single instance.** Launching the app again just brings up the running instance.

**Limitation: administrator windows.** Windows does not let a normal-user program send
input to programs running as administrator (UIPI). Examples are Task Manager, an
elevated terminal, and some anti-cheat games. To use KeyToMouse in those, run
KeyToMouse as administrator too. Nothing else needs elevation.

**Limitation: force-killed process.** If the process is killed from Task Manager while a
key is held, nothing can run to release the button. Click that mouse button once to
release it.

## Configuration file

Settings live in `%APPDATA%\KeyToMouse\config.json`, which is loaded automatically at
start-up:

```json
{
  "version": 1,
  "enabled": true,
  "startWithWindows": false,
  "closeToTray": true,
  "ignoreInjectedKeys": true,
  "trayNoticeShown": false,
  "mappings": [
    { "key": "F8", "vk": 119, "modifiers": [], "button": "middle" },
    { "key": "F9", "vk": 120, "modifiers": ["ctrl"], "button": "x1" }
  ]
}
```

- `button`: `left`, `right`, `middle`, `x1` (button 4 / Back) or `x2` (button 5 / Forward).
- `modifiers`: any of `ctrl`, `shift`, `alt`, `win`.
- `vk` is the Windows virtual-key code and takes precedence over `key`. When editing
  by hand you may give only `key`, using names such as `F8`, `A`, `Numpad5`,
  `RightCtrl`, `CapsLock` or `Semicolon` (see `src/key_names.cpp`).
- `ignoreInjectedKeys`: set to `false` to also remap keys sent by other software
  (on-screen keyboards, macro tools). KeyToMouse's own input is always ignored.

The file is written atomically, via a temporary file and then a replace. If it is ever
invalid, KeyToMouse starts with defaults, keeps the broken file as `config.json.bak`,
and tells you in the window.

Command-line options:

- `--minimized` starts in the tray. The autostart entry uses this.
- `--config "<path>"` uses a different settings file (portable use).

## Building from source

### Windows: Visual Studio Build Tools (MSVC)

1. Install [Build Tools for Visual Studio](https://visualstudio.microsoft.com/visual-cpp-build-tools/)
   with the **Desktop development with C++** workload. It includes the MSVC compiler,
   the Windows SDK, CMake and Ninja.
2. Open a normal command prompt in the project folder and run:

   ```bat
   build.bat
   ```

   The script finds the Build Tools via `vswhere`, configures CMake, builds the
   Release configuration, runs the unit tests and copies the result to
   `dist\KeyToMouse.exe`. Use `build.bat debug` for a debug build.

Manual equivalent, from a *x64 Native Tools Command Prompt*:

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build\unit_tests.exe
```

You can also open the folder directly in Visual Studio, which has CMake support built in.

### Linux: cross-compile with MinGW-w64

You need [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) or `mingw-w64-gcc`, plus CMake:

```bash
MINGW_ROOT=~/.local/opt/llvm-mingw ./build.sh            # build + native unit tests
MINGW_ROOT=~/.local/opt/llvm-mingw ./build.sh --test-wine # also run Windows tests in Wine
```

The MinGW build is statically linked and depends only on DLLs that ship with
Windows 10/11.

### Tests

- `unit_tests`: the remapping engine, covering hold/release, auto-repeat, modifiers,
  disable-while-held and swallowing orphan key-ups. It also covers the JSON parser,
  config validation and the key table. Builds and runs on Windows and Linux.
- `integration_test <path\to\KeyToMouse.exe>`: starts the real app with a temporary
  config, synthesizes keystrokes and observes the result with its own low-level hooks.
  It covers:
  - autostart registration
  - F8 press, hold and release
  - auto-repeat
  - pass-through of unmapped keys
  - Ctrl/Shift combinations
  - disable, and disable while held
  - exit while held, which must release the button
  - delivery of `WM_MBUTTONDOWN`/`UP` to a real window under the cursor
  - leaving the config file untouched

  It restores any existing autostart entry afterwards. Keep your hands off the keyboard
  and mouse while it runs.

### Manual test checklist (Windows 11)

1. Start KeyToMouse: F8 → Middle click is listed and the toggle is on.
2. In Chrome, hover over a link and press F8: it opens in a new tab. Hold F8 on a page:
   auto-scroll stays active until you release F8.
3. In File Explorer, F8 on a folder opens it in a new window or tab.
4. Turn the toggle off (or use tray → Enable remapping). F8 behaves as a normal key again,
   for example F8 in a Visual Studio debugger.
5. Hold F8 and choose tray → Exit (use the keyboard menu key or a second mouse).
   Middle-drag in an app stops and nothing stays pressed.
6. Tick *Launch when Windows starts*, Save, and restart Windows. KeyToMouse starts in
   the tray with your mappings.

## Project structure

```
CMakeLists.txt              build definition (MSVC and MinGW)
build.bat                   Windows build script (Visual Studio Build Tools)
build.sh                    Linux cross-compile script
cmake/mingw-w64-x86_64.cmake  cross-compilation toolchain file
resources/                  icons, manifest (DPI awareness, visual styles, asInvoker), version info
scripts/make_icons.py       regenerates the .ico files (pure Python)
src/
  main.cpp                  entry point, single instance, crash safety
  app.cpp/.h                application controller (glues everything together)
  gui.cpp/.h                settings window (Win32 + GDI+, per-monitor DPI aware)
  keyboard_hook.cpp/.h      WH_KEYBOARD_LL hook on a dedicated thread
  remap_engine.cpp/.h       platform-independent key → button state machine
  mouse_simulator.cpp/.h    SendInput mouse buttons, reference counted
  config.cpp/.h             settings model + JSON (de)serialization
  config_manager.cpp/.h     config file location, atomic save, corruption recovery
  json.cpp/.h               small dependency-free JSON parser/serializer
  key_names.cpp/.h          supported keys and their names
  startup_manager.cpp/.h    HKCU Run key (launch at login)
  tray_manager.cpp/.h       notification area icon and menu
  win_util.cpp/.h           shared Win32 helpers and message IDs
tests/
  unit_tests.cpp
  integration_test.cpp
```
