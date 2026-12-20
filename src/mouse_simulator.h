// mouse_simulator.h - synthesizes mouse button events with SendInput().
//
// Press/release are reference counted per button, so two keys mapped to the
// same button produce exactly one button-down and one button-up. All state is
// atomic so emergencyReleaseAll() can run from a crash handler on any thread.
#pragma once

#include "remap_engine.h"
#include "win_util.h"

class MouseSimulator {
public:
    // Tag stored in dwExtraInfo of every event we inject, so our own input can
    // always be recognised.
    static constexpr ULONG_PTR kSignature = 0x4B544D31;  // "KTM1"

    // Increment the hold count; sends button-down on 0 -> 1.
    static bool press(MouseButton b);
    // Decrement the hold count; sends button-up on 1 -> 0. Safe to call when
    // the button is not held (no-op).
    static bool release(MouseButton b);
    // Releases every held button regardless of its count.
    static void releaseAll();
    // Re-sends button-up for releases that SendInput reported as failed
    // (e.g. while the secure desktop was active).
    static void retryFailedReleases();
    static bool anyHeld();

    // Crash-safe variant of releaseAll (no allocation, no locks).
    static void emergencyReleaseAll();

private:
    static bool send(MouseButton b, bool down);
};
