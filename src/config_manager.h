// config_manager.h - loads and saves the JSON configuration file.
//
// Default location: %APPDATA%\KeyToMouse\config.json. Saving is atomic (write
// to a temporary file, then replace), so a crash or power loss can never leave
// a half-written config behind.
#pragma once

#include <string>

#include "config.h"

class ConfigManager {
public:
    enum class LoadResult { Loaded, NotFound, Corrupt };

    explicit ConfigManager(std::wstring path = defaultPath());

    // On NotFound or Corrupt, cfg is set to defaults. A corrupt file is kept
    // as config.json.bak so the user can recover it. message describes
    // problems (corruption, skipped entries) and is empty otherwise.
    LoadResult load(Config& cfg, std::wstring& message) const;
    bool save(const Config& cfg, std::wstring& error) const;

    const std::wstring& path() const { return path_; }
    static std::wstring defaultPath();

private:
    std::wstring path_;
};
