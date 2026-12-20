#include "config_manager.h"

#include "win_util.h"

#include <shlobj.h>

#include <vector>

namespace {

std::wstring errorText(DWORD code) {
    wchar_t* buf = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                             nullptr, code, 0, reinterpret_cast<wchar_t*>(&buf), 0, nullptr);
    std::wstring s = (n && buf) ? std::wstring(buf, n) : L"error " + std::to_wstring(code);
    if (buf) LocalFree(buf);
    while (!s.empty() && (s.back() == L'\n' || s.back() == L'\r' || s.back() == L' ')) s.pop_back();
    return s;
}

std::wstring parentDirectory(const std::wstring& path) {
    size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? std::wstring() : path.substr(0, pos);
}

bool ensureDirectory(const std::wstring& dir) {
    if (dir.empty()) return true;
    DWORD attrs = GetFileAttributesW(dir.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES) return (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (!ensureDirectory(parentDirectory(dir))) return false;
    return CreateDirectoryW(dir.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
}

bool readFile(const std::wstring& path, std::string& out, DWORD& error) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        error = GetLastError();
        return false;
    }
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(f, &size) || size.QuadPart > 4 * 1024 * 1024) {
        error = size.QuadPart > 4 * 1024 * 1024 ? ERROR_FILE_TOO_LARGE : GetLastError();
        CloseHandle(f);
        return false;
    }
    out.resize(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    BOOL ok = out.empty() ? TRUE : ReadFile(f, &out[0], static_cast<DWORD>(out.size()), &read, nullptr);
    error = ok ? 0 : GetLastError();
    CloseHandle(f);
    if (ok) out.resize(read);
    return ok != FALSE;
}

}  // namespace

ConfigManager::ConfigManager(std::wstring path) : path_(std::move(path)) {}

std::wstring ConfigManager::defaultPath() {
    PWSTR appData = nullptr;
    std::wstring base;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, KF_FLAG_CREATE, nullptr, &appData)) && appData) {
        base = appData;
    }
    if (appData) CoTaskMemFree(appData);
    if (base.empty()) {
        // Fall back to the executable's directory.
        base = parentDirectory(executablePath());
        return base + L"\\config.json";
    }
    return base + L"\\KeyToMouse\\config.json";
}

ConfigManager::LoadResult ConfigManager::load(Config& cfg, std::wstring& message) const {
    message.clear();
    std::string text;
    DWORD err = 0;
    if (!readFile(path_, text, err)) {
        cfg = Config::defaults();
        if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) return LoadResult::NotFound;
        message = L"Could not read settings (" + errorText(err) + L"). Using defaults.";
        return LoadResult::Corrupt;
    }

    std::string parseError;
    std::vector<std::string> warnings;
    if (!parseConfig(text, cfg, parseError, &warnings)) {
        cfg = Config::defaults();
        std::wstring backup = path_ + L".bak";
        CopyFileW(path_.c_str(), backup.c_str(), FALSE);
        message = L"Settings file was invalid (" + toWide(parseError) + L"). Defaults loaded; the old file was saved as " +
                  backup + L".";
        return LoadResult::Corrupt;
    }
    if (!warnings.empty()) {
        message = L"Some saved mappings were skipped: " + toWide(warnings.front());
        if (warnings.size() > 1) message += L" (+" + std::to_wstring(warnings.size() - 1) + L" more)";
    }
    return LoadResult::Loaded;
}

bool ConfigManager::save(const Config& cfg, std::wstring& error) const {
    error.clear();
    if (!ensureDirectory(parentDirectory(path_))) {
        error = L"Could not create folder " + parentDirectory(path_) + L": " + errorText(GetLastError());
        return false;
    }
    std::string text = serializeConfig(cfg);
    std::wstring temp = path_ + L".tmp";

    HANDLE f = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        error = L"Could not write " + temp + L": " + errorText(GetLastError());
        return false;
    }
    DWORD written = 0;
    BOOL ok = WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    DWORD writeErr = GetLastError();
    if (ok) FlushFileBuffers(f);
    CloseHandle(f);
    if (!ok || written != text.size()) {
        DeleteFileW(temp.c_str());
        error = L"Could not write settings: " + errorText(ok ? ERROR_WRITE_FAULT : writeErr);
        return false;
    }
    if (!MoveFileExW(temp.c_str(), path_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DWORD moveErr = GetLastError();
        DeleteFileW(temp.c_str());
        error = L"Could not replace " + path_ + L": " + errorText(moveErr);
        return false;
    }
    return true;
}
