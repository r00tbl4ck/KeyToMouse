#include "mouse_simulator.h"

#include <atomic>

namespace {
std::atomic<int> g_holdCount[kMouseButtonSlots];
std::atomic<bool> g_failedRelease[kMouseButtonSlots];

int slot(MouseButton b) {
    int i = static_cast<int>(b);
    return (i > 0 && i < kMouseButtonSlots) ? i : 0;
}
}  // namespace

bool MouseSimulator::send(MouseButton b, bool down) {
    // SendInput's LEFT/RIGHT flags refer to the physical buttons; honour the
    // "switch primary and secondary buttons" accessibility setting so that
    // "Left click" always means the primary button.
    if (GetSystemMetrics(SM_SWAPBUTTON)) {
        if (b == MouseButton::Left) b = MouseButton::Right;
        else if (b == MouseButton::Right) b = MouseButton::Left;
    }

    INPUT in = {};
    in.type = INPUT_MOUSE;
    in.mi.dwExtraInfo = kSignature;
    switch (b) {
        case MouseButton::Left: in.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP; break;
        case MouseButton::Right: in.mi.dwFlags = down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP; break;
        case MouseButton::Middle: in.mi.dwFlags = down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP; break;
        case MouseButton::X1:
            in.mi.dwFlags = down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP;
            in.mi.mouseData = XBUTTON1;
            break;
        case MouseButton::X2:
            in.mi.dwFlags = down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP;
            in.mi.mouseData = XBUTTON2;
            break;
        default: return false;
    }
    return SendInput(1, &in, sizeof(INPUT)) == 1;
}

bool MouseSimulator::press(MouseButton b) {
    int i = slot(b);
    if (!i) return false;
    if (g_holdCount[i].fetch_add(1) == 0) {
        g_failedRelease[i] = false;
        if (!send(b, true)) {
            g_holdCount[i].fetch_sub(1);
            return false;
        }
    }
    return true;
}

bool MouseSimulator::release(MouseButton b) {
    int i = slot(b);
    if (!i) return false;
    int current = g_holdCount[i].load();
    while (current > 0 && !g_holdCount[i].compare_exchange_weak(current, current - 1)) {
    }
    if (current != 1) return true;  // still held by another key, or was not held
    if (!send(b, false)) {
        g_failedRelease[i] = true;
        return false;
    }
    return true;
}

void MouseSimulator::releaseAll() {
    for (int i = 1; i < kMouseButtonSlots; ++i) {
        if (g_holdCount[i].exchange(0) > 0) {
            if (!send(static_cast<MouseButton>(i), false)) g_failedRelease[i] = true;
        }
    }
}

void MouseSimulator::retryFailedReleases() {
    for (int i = 1; i < kMouseButtonSlots; ++i) {
        if (g_failedRelease[i] && g_holdCount[i].load() == 0) {
            if (send(static_cast<MouseButton>(i), false)) g_failedRelease[i] = false;
        }
    }
}

bool MouseSimulator::anyHeld() {
    for (int i = 1; i < kMouseButtonSlots; ++i)
        if (g_holdCount[i].load() > 0) return true;
    return false;
}

void MouseSimulator::emergencyReleaseAll() {
    for (int i = 1; i < kMouseButtonSlots; ++i) {
        if (g_holdCount[i].exchange(0) > 0) send(static_cast<MouseButton>(i), false);
    }
}
