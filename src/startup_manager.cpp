#include "startup_manager.h"

#include <vector>

#include "win_util.h"

namespace {
constexpr const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* kValueName = L"KeyToMouse";

std::wstring describe(LSTATUS status) {
    wchar_t* buf = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                             nullptr, static_cast<DWORD>(status), 0, reinterpret_cast<wchar_t*>(&buf), 0, nullptr);
    std::wstring s = (n && buf) ? std::wstring(buf, n) : L"error " + std::to_wstring(status);
    if (buf) LocalFree(buf);
    while (!s.empty() && (s.back() == L'\n' || s.back() == L'\r' || s.back() == L' ')) s.pop_back();
    return s;
}

bool readValue(std::wstring& out) {
    DWORD type = 0, size = 0;
    LSTATUS st = RegGetValueW(HKEY_CURRENT_USER, kRunKey, kValueName, RRF_RT_REG_SZ, &type, nullptr, &size);
    if (st != ERROR_SUCCESS || size == 0) return false;
    std::vector<wchar_t> buf(size / sizeof(wchar_t) + 1);
    st = RegGetValueW(HKEY_CURRENT_USER, kRunKey, kValueName, RRF_RT_REG_SZ, &type, buf.data(), &size);
    if (st != ERROR_SUCCESS) return false;
    out.assign(buf.data());
    return true;
}
}  // namespace

namespace startup {

std::wstring commandLine(const std::wstring& configPathOverride) {
    std::wstring cmd = L"\"" + executablePath() + L"\" --minimized";
    if (!configPathOverride.empty()) cmd += L" --config \"" + configPathOverride + L"\"";
    return cmd;
}

bool isRegistered() {
    std::wstring v;
    return readValue(v);
}

bool isRegisteredAs(const std::wstring& command) {
    std::wstring v;
    return readValue(v) && CompareStringOrdinal(v.c_str(), -1, command.c_str(), -1, TRUE) == CSTR_EQUAL;
}

bool enable(const std::wstring& command, std::wstring& error) {
    HKEY key = nullptr;
    LSTATUS st = RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (st != ERROR_SUCCESS) {
        error = L"Could not open the Windows startup registry key: " + describe(st);
        return false;
    }
    st = RegSetValueExW(key, kValueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()),
                        static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    if (st != ERROR_SUCCESS) {
        error = L"Could not register KeyToMouse for startup: " + describe(st);
        return false;
    }
    return true;
}

bool disable(std::wstring& error) {
    HKEY key = nullptr;
    LSTATUS st = RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &key);
    if (st == ERROR_FILE_NOT_FOUND) return true;
    if (st != ERROR_SUCCESS) {
        error = L"Could not open the Windows startup registry key: " + describe(st);
        return false;
    }
    st = RegDeleteValueW(key, kValueName);
    RegCloseKey(key);
    if (st != ERROR_SUCCESS && st != ERROR_FILE_NOT_FOUND) {
        error = L"Could not remove KeyToMouse from startup: " + describe(st);
        return false;
    }
    return true;
}

}  // namespace startup
