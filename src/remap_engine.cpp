#include "remap_engine.h"

namespace {

int bitCount(uint8_t v) {
    int n = 0;
    while (v) {
        n += v & 1;
        v >>= 1;
    }
    return n;
}

}  // namespace

const char* mouseButtonId(MouseButton b) {
    switch (b) {
        case MouseButton::Left: return "left";
        case MouseButton::Right: return "right";
        case MouseButton::Middle: return "middle";
        case MouseButton::X1: return "x1";
        case MouseButton::X2: return "x2";
        default: return "none";
    }
}

const char* mouseButtonLabel(MouseButton b) {
    switch (b) {
        case MouseButton::Left: return "Left click";
        case MouseButton::Right: return "Right click";
        case MouseButton::Middle: return "Middle click (wheel button)";
        case MouseButton::X1: return "Mouse button 4 (Back)";
        case MouseButton::X2: return "Mouse button 5 (Forward)";
        default: return "None";
    }
}

MouseButton mouseButtonFromId(const std::string& id) {
    if (id == "left") return MouseButton::Left;
    if (id == "right") return MouseButton::Right;
    if (id == "middle") return MouseButton::Middle;
    if (id == "x1" || id == "button4") return MouseButton::X1;
    if (id == "x2" || id == "button5") return MouseButton::X2;
    return MouseButton::None;
}

const std::vector<MouseButton>& allMouseButtons() {
    static const std::vector<MouseButton> buttons = {
        MouseButton::Middle, MouseButton::Left, MouseButton::Right, MouseButton::X1, MouseButton::X2,
    };
    return buttons;
}

std::string modifiersToString(uint8_t mods) {
    std::string s;
    auto add = [&s](const char* name) {
        if (!s.empty()) s += " + ";
        s += name;
    };
    if (mods & Mod::Ctrl) add("Ctrl");
    if (mods & Mod::Shift) add("Shift");
    if (mods & Mod::Alt) add("Alt");
    if (mods & Mod::Win) add("Win");
    return s;
}

uint8_t modifierFromId(const std::string& id) {
    if (id == "ctrl") return Mod::Ctrl;
    if (id == "shift") return Mod::Shift;
    if (id == "alt") return Mod::Alt;
    if (id == "win") return Mod::Win;
    return 0;
}

const Mapping* RemapEngine::findMapping(uint16_t vk, uint8_t heldModifiers) const {
    const Mapping* best = nullptr;
    int bestBits = -1;
    for (const Mapping& m : mappings_) {
        if (m.vk != vk || m.button == MouseButton::None) continue;
        if ((m.modifiers & heldModifiers) != m.modifiers) continue;
        int bits = bitCount(m.modifiers);
        if (bits > bestBits) {
            best = &m;
            bestBits = bits;
        }
    }
    return best;
}

KeyDecision RemapEngine::onKey(uint16_t vk, bool down, uint8_t heldModifiers) {
    KeyDecision d;
    if (vk == 0 || vk >= 256) return d;

    if (down) {
        // A fresh press always cancels a pending "swallow the key-up": the
        // application is going to see this press, so it must see its release.
        swallowUp_[vk] = false;

        if (active_[vk] != MouseButton::None) {
            // Keyboard auto-repeat while the button is held: swallow, never
            // send another button-down.
            d.swallow = true;
            return d;
        }
        if (!enabled_) return d;

        const Mapping* m = findMapping(vk, heldModifiers);
        if (!m) return d;

        active_[vk] = m->button;
        d.swallow = true;
        d.press = m->button;
        return d;
    }

    // Key up.
    if (active_[vk] != MouseButton::None) {
        d.release = active_[vk];
        active_[vk] = MouseButton::None;
        d.swallow = true;
        return d;
    }
    if (swallowUp_[vk]) {
        swallowUp_[vk] = false;
        d.swallow = true;
    }
    return d;
}

std::vector<MouseButton> RemapEngine::releaseAll() {
    std::vector<MouseButton> released;
    for (size_t vk = 0; vk < active_.size(); ++vk) {
        if (active_[vk] != MouseButton::None) {
            released.push_back(active_[vk]);
            active_[vk] = MouseButton::None;
            swallowUp_[vk] = true;
        }
    }
    return released;
}

void RemapEngine::markSwallowUp(uint16_t vk) {
    if (vk < 256) swallowUp_[vk] = true;
}

bool RemapEngine::anyActive() const {
    for (MouseButton b : active_)
        if (b != MouseButton::None) return true;
    return false;
}
