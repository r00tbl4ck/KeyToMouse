#include "config.h"

#include <cmath>

#include "json.h"
#include "key_names.h"

Config Config::defaults() {
    Config c;
    c.mappings.push_back(Mapping{0x77 /* VK_F8 */, 0, MouseButton::Middle});
    return c;
}

std::string serializeConfig(const Config& cfg) {
    json::Value root = json::Value::makeObject();
    root.set("version", 1);
    root.set("enabled", cfg.enabled);
    root.set("startWithWindows", cfg.startWithWindows);
    root.set("closeToTray", cfg.closeToTray);
    root.set("ignoreInjectedKeys", cfg.ignoreInjectedKeys);
    root.set("trayNoticeShown", cfg.trayNoticeShown);

    json::Value list = json::Value::makeArray();
    for (const Mapping& m : cfg.mappings) {
        json::Value entry = json::Value::makeObject();
        const KeyInfo* key = findKeyByVk(m.vk);
        if (key) entry.set("key", key->id);
        entry.set("vk", static_cast<int>(m.vk));
        json::Value mods = json::Value::makeArray();
        if (m.modifiers & Mod::Ctrl) mods.push("ctrl");
        if (m.modifiers & Mod::Shift) mods.push("shift");
        if (m.modifiers & Mod::Alt) mods.push("alt");
        if (m.modifiers & Mod::Win) mods.push("win");
        entry.set("modifiers", std::move(mods));
        entry.set("button", mouseButtonId(m.button));
        list.push(std::move(entry));
    }
    root.set("mappings", std::move(list));
    return json::serialize(root, 2);
}

bool parseConfig(const std::string& text, Config& out, std::string& error, std::vector<std::string>* warnings) {
    json::Value root;
    if (!json::parse(text, root, error)) return false;
    if (!root.isObject()) {
        error = "top-level value is not an object";
        return false;
    }

    Config cfg = Config::defaults();
    auto readBool = [&root](const char* name, bool& field) {
        if (const json::Value* v = root.find(name))
            if (v->isBool()) field = v->asBool();
    };
    readBool("enabled", cfg.enabled);
    readBool("startWithWindows", cfg.startWithWindows);
    readBool("closeToTray", cfg.closeToTray);
    readBool("ignoreInjectedKeys", cfg.ignoreInjectedKeys);
    readBool("trayNoticeShown", cfg.trayNoticeShown);

    auto warn = [warnings](const std::string& w) {
        if (warnings) warnings->push_back(w);
    };

    if (const json::Value* list = root.find("mappings")) {
        if (!list->isArray()) {
            warn("'mappings' is not an array; using default mappings");
        } else {
            cfg.mappings.clear();
            size_t index = 0;
            for (const json::Value& entry : list->items()) {
                ++index;
                if (!entry.isObject()) {
                    warn("mapping " + std::to_string(index) + " is not an object");
                    continue;
                }
                Mapping m;
                bool haveKey = false;
                if (const json::Value* vk = entry.find("vk")) {
                    double n = vk->asNumber(-1);
                    if (n >= 1 && n <= 254 && n == std::floor(n)) {
                        m.vk = static_cast<uint16_t>(n);
                        haveKey = true;
                    }
                }
                if (!haveKey) {
                    if (const json::Value* name = entry.find("key")) {
                        if (const KeyInfo* k = findKeyById(name->asString())) {
                            m.vk = k->vk;
                            haveKey = true;
                        }
                    }
                }
                if (!haveKey) {
                    warn("mapping " + std::to_string(index) + " has no valid key");
                    continue;
                }
                m.modifiers = 0;
                if (const json::Value* mods = entry.find("modifiers")) {
                    for (const json::Value& mod : mods->items()) m.modifiers |= modifierFromId(mod.asString());
                }
                const json::Value* button = entry.find("button");
                m.button = button ? mouseButtonFromId(button->asString()) : MouseButton::None;
                if (m.button == MouseButton::None) {
                    warn("mapping " + std::to_string(index) + " has no valid mouse button");
                    continue;
                }
                bool duplicate = false;
                for (const Mapping& existing : cfg.mappings)
                    if (existing.sameTrigger(m)) duplicate = true;
                if (duplicate) {
                    warn("mapping " + std::to_string(index) + " duplicates an earlier mapping");
                    continue;
                }
                cfg.mappings.push_back(m);
            }
        }
    }

    out = std::move(cfg);
    return true;
}
