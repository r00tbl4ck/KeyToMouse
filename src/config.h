// config.h - application settings and their JSON (de)serialization.
// Platform independent; file I/O lives in config_manager.
#pragma once

#include <string>
#include <vector>

#include "remap_engine.h"

struct Config {
    bool enabled = true;             // remapping active
    bool startWithWindows = false;   // HKCU Run entry
    bool closeToTray = true;         // window close button hides to tray
    bool ignoreInjectedKeys = true;  // ignore keys synthesized by other software
    bool trayNoticeShown = false;    // "still running in the tray" balloon shown once
    std::vector<Mapping> mappings;

    // F8 -> middle click, remapping enabled, no autostart.
    static Config defaults();
};

std::string serializeConfig(const Config& cfg);

// Parses text into out. Unknown fields are ignored, missing fields keep their
// default value, invalid mapping entries are skipped (and reported in
// warnings). Returns false only if the text is not a valid JSON object.
bool parseConfig(const std::string& text, Config& out, std::string& error, std::vector<std::string>* warnings = nullptr);
