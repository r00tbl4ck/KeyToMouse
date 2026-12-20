// remap_engine.h - platform-independent remapping logic.
//
// The engine decides, for every physical key event, whether the key should be
// swallowed and which simulated mouse button (if any) must be pressed or
// released. It owns the "which key is currently holding which button" state,
// which is what prevents auto-repeat floods and stuck buttons.
//
// This file deliberately has no Windows dependency so it can be unit tested on
// any platform.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

enum class MouseButton : uint8_t {
    None = 0,
    Left = 1,
    Right = 2,
    Middle = 3,
    X1 = 4,  // "Mouse button 4" (usually Back)
    X2 = 5,  // "Mouse button 5" (usually Forward)
};
constexpr int kMouseButtonSlots = 6;  // index 0 unused

namespace Mod {
constexpr uint8_t Ctrl = 0x1;
constexpr uint8_t Shift = 0x2;
constexpr uint8_t Alt = 0x4;
constexpr uint8_t Win = 0x8;
constexpr uint8_t All = Ctrl | Shift | Alt | Win;
}  // namespace Mod

struct Mapping {
    uint16_t vk = 0;            // Windows virtual-key code (1..254)
    uint8_t modifiers = 0;      // Mod::* bit mask that must be held (0 = any)
    MouseButton button = MouseButton::Middle;

    bool sameTrigger(const Mapping& o) const { return vk == o.vk && modifiers == o.modifiers; }
    bool operator==(const Mapping& o) const { return sameTrigger(o) && button == o.button; }
};

// Stable identifiers used in the JSON config ("left", "middle", "x1", ...).
const char* mouseButtonId(MouseButton b);
// Human readable label ("Middle click (wheel button)").
const char* mouseButtonLabel(MouseButton b);
MouseButton mouseButtonFromId(const std::string& id);
const std::vector<MouseButton>& allMouseButtons();

// "Ctrl + Shift" or "" when no modifier is required.
std::string modifiersToString(uint8_t mods);
// Stable identifiers for JSON: "ctrl", "shift", "alt", "win".
uint8_t modifierFromId(const std::string& id);

struct KeyDecision {
    bool swallow = false;                     // true = block the key from reaching apps
    MouseButton press = MouseButton::None;    // button to press now
    MouseButton release = MouseButton::None;  // button to release now
};

class RemapEngine {
public:
    void setMappings(std::vector<Mapping> mappings) { mappings_ = std::move(mappings); }
    const std::vector<Mapping>& mappings() const { return mappings_; }

    void setEnabled(bool enabled) { enabled_ = enabled; }
    bool enabled() const { return enabled_; }

    // Process one physical key event. heldModifiers is the Mod::* mask of
    // modifier keys currently held (excluding the event's own key).
    KeyDecision onKey(uint16_t vk, bool down, uint8_t heldModifiers);

    // Forget every active key. Returns the buttons (one entry per active key)
    // that must be released. The key-up events of those keys are swallowed
    // later so applications never see an orphan key-up.
    std::vector<MouseButton> releaseAll();

    // Swallow the next key-up of vk (used when a key press is consumed by the
    // "detect key" feature).
    void markSwallowUp(uint16_t vk);

    bool isKeyActive(uint16_t vk) const { return vk < 256 && active_[vk] != MouseButton::None; }
    bool anyActive() const;

    // Picks the most specific mapping for vk whose modifiers are all held.
    const Mapping* findMapping(uint16_t vk, uint8_t heldModifiers) const;

private:
    std::vector<Mapping> mappings_;
    bool enabled_ = true;
    std::array<MouseButton, 256> active_{};  // key -> button it is holding
    std::array<bool, 256> swallowUp_{};
};
