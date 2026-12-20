// key_names.h - table of supported keyboard keys (virtual-key codes).
// Platform independent: the VK values are the documented Windows constants.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct KeyInfo {
    uint16_t vk;
    const char* id;     // stable identifier stored in the config ("F8", "Semicolon")
    const char* label;  // text shown in the UI ("F8", "; :  (Semicolon)")
};

const std::vector<KeyInfo>& allKeys();
const KeyInfo* findKeyByVk(uint16_t vk);
const KeyInfo* findKeyById(const std::string& id);  // case-insensitive

// Display label, or "Key 0xNN" for codes that are not in the table.
std::string keyLabel(uint16_t vk);
