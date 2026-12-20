#include "key_names.h"

#include <cctype>
#include <cstdio>

namespace {

std::vector<KeyInfo> buildTable() {
    std::vector<KeyInfo> t;
    // Function keys first: they are the most common choice for remapping.
    static const char* const fnames[24] = {"F1",  "F2",  "F3",  "F4",  "F5",  "F6",  "F7",  "F8",
                                           "F9",  "F10", "F11", "F12", "F13", "F14", "F15", "F16",
                                           "F17", "F18", "F19", "F20", "F21", "F22", "F23", "F24"};
    for (int i = 0; i < 24; ++i) t.push_back({static_cast<uint16_t>(0x70 + i), fnames[i], fnames[i]});

    static const char* const letters[26] = {"A", "B", "C", "D", "E", "F", "G", "H", "I",
                                            "J", "K", "L", "M", "N", "O", "P", "Q", "R",
                                            "S", "T", "U", "V", "W", "X", "Y", "Z"};
    for (int i = 0; i < 26; ++i) t.push_back({static_cast<uint16_t>(0x41 + i), letters[i], letters[i]});

    static const char* const digits[10] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"};
    for (int i = 0; i < 10; ++i) t.push_back({static_cast<uint16_t>(0x30 + i), digits[i], digits[i]});

    static const char* const numpadIds[10] = {"Numpad0", "Numpad1", "Numpad2", "Numpad3", "Numpad4",
                                              "Numpad5", "Numpad6", "Numpad7", "Numpad8", "Numpad9"};
    static const char* const numpadLabels[10] = {"Numpad 0", "Numpad 1", "Numpad 2", "Numpad 3",
                                                 "Numpad 4", "Numpad 5", "Numpad 6", "Numpad 7",
                                                 "Numpad 8", "Numpad 9"};
    for (int i = 0; i < 10; ++i) t.push_back({static_cast<uint16_t>(0x60 + i), numpadIds[i], numpadLabels[i]});

    const KeyInfo rest[] = {
        {0x6A, "NumpadMultiply", "Numpad *"},
        {0x6B, "NumpadAdd", "Numpad +"},
        {0x6C, "NumpadSeparator", "Numpad Separator"},
        {0x6D, "NumpadSubtract", "Numpad -"},
        {0x6E, "NumpadDecimal", "Numpad ."},
        {0x6F, "NumpadDivide", "Numpad /"},
        {0x90, "NumLock", "Num Lock"},

        {0x1B, "Escape", "Esc"},
        {0x09, "Tab", "Tab"},
        {0x14, "CapsLock", "Caps Lock"},
        {0x20, "Space", "Space"},
        {0x0D, "Enter", "Enter"},
        {0x08, "Backspace", "Backspace"},
        {0x2D, "Insert", "Insert"},
        {0x2E, "Delete", "Delete"},
        {0x24, "Home", "Home"},
        {0x23, "End", "End"},
        {0x21, "PageUp", "Page Up"},
        {0x22, "PageDown", "Page Down"},
        {0x25, "Left", "Left Arrow"},
        {0x26, "Up", "Up Arrow"},
        {0x27, "Right", "Right Arrow"},
        {0x28, "Down", "Down Arrow"},
        {0x2C, "PrintScreen", "Print Screen"},
        {0x91, "ScrollLock", "Scroll Lock"},
        {0x13, "Pause", "Pause / Break"},
        {0x0C, "Clear", "Clear"},
        {0x5D, "Menu", "Menu (Application key)"},

        {0xA0, "LeftShift", "Left Shift"},
        {0xA1, "RightShift", "Right Shift"},
        {0xA2, "LeftCtrl", "Left Ctrl"},
        {0xA3, "RightCtrl", "Right Ctrl"},
        {0xA4, "LeftAlt", "Left Alt"},
        {0xA5, "RightAlt", "Right Alt (AltGr)"},
        {0x5B, "LeftWin", "Left Windows"},
        {0x5C, "RightWin", "Right Windows"},

        {0xC0, "Backtick", "` ~  (Backtick)"},
        {0xBD, "Minus", "- _  (Minus)"},
        {0xBB, "Equals", "= +  (Equals)"},
        {0xDB, "LeftBracket", "[ {  (Left bracket)"},
        {0xDD, "RightBracket", "] }  (Right bracket)"},
        {0xDC, "Backslash", "\\ |  (Backslash)"},
        {0xBA, "Semicolon", "; :  (Semicolon)"},
        {0xDE, "Quote", "' \"  (Quote)"},
        {0xBC, "Comma", ", <  (Comma)"},
        {0xBE, "Period", ". >  (Period)"},
        {0xBF, "Slash", "/ ?  (Slash)"},
        {0xE2, "Oem102", "< >  (ISO extra key)"},
        {0xDF, "Oem8", "OEM 8"},

        {0xA6, "BrowserBack", "Browser Back"},
        {0xA7, "BrowserForward", "Browser Forward"},
        {0xA8, "BrowserRefresh", "Browser Refresh"},
        {0xA9, "BrowserStop", "Browser Stop"},
        {0xAA, "BrowserSearch", "Browser Search"},
        {0xAB, "BrowserFavorites", "Browser Favorites"},
        {0xAC, "BrowserHome", "Browser Home"},
        {0xAD, "VolumeMute", "Volume Mute"},
        {0xAE, "VolumeDown", "Volume Down"},
        {0xAF, "VolumeUp", "Volume Up"},
        {0xB0, "MediaNext", "Media Next Track"},
        {0xB1, "MediaPrevious", "Media Previous Track"},
        {0xB2, "MediaStop", "Media Stop"},
        {0xB3, "MediaPlayPause", "Media Play / Pause"},
        {0xB4, "LaunchMail", "Launch Mail"},
        {0xB5, "LaunchMedia", "Launch Media"},
        {0xB6, "LaunchApp1", "Launch App 1"},
        {0xB7, "LaunchApp2", "Launch App 2"},
    };
    for (const KeyInfo& k : rest) t.push_back(k);
    return t;
}

bool equalsIgnoreCase(const char* a, const std::string& b) {
    size_t i = 0;
    for (; a[i] != '\0'; ++i) {
        if (i >= b.size()) return false;
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    }
    return i == b.size();
}

}  // namespace

const std::vector<KeyInfo>& allKeys() {
    static const std::vector<KeyInfo> table = buildTable();
    return table;
}

const KeyInfo* findKeyByVk(uint16_t vk) {
    for (const KeyInfo& k : allKeys())
        if (k.vk == vk) return &k;
    return nullptr;
}

const KeyInfo* findKeyById(const std::string& id) {
    for (const KeyInfo& k : allKeys())
        if (equalsIgnoreCase(k.id, id)) return &k;
    return nullptr;
}

std::string keyLabel(uint16_t vk) {
    if (const KeyInfo* k = findKeyByVk(vk)) return k->label;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "Key 0x%02X", static_cast<unsigned>(vk));
    return buf;
}
