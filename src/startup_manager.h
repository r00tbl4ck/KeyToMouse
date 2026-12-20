// startup_manager.h - "launch when Windows starts" via the per-user Run key
// (HKCU\Software\Microsoft\Windows\CurrentVersion\Run). No administrator
// rights are needed.
#pragma once

#include <string>

namespace startup {

// Command line registered for autostart: "<exe>" --minimized [--config "<path>"].
std::wstring commandLine(const std::wstring& configPathOverride);

// True if a Run entry for KeyToMouse exists (whatever path it points to).
bool isRegistered();
// True if the Run entry exists and matches commandLine() exactly.
bool isRegisteredAs(const std::wstring& command);

bool enable(const std::wstring& command, std::wstring& error);
bool disable(std::wstring& error);

}  // namespace startup
