// unit_tests.cpp - tests for the platform-independent core (remap engine,
// JSON, config serialization, key table). Builds on Windows and Linux.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "../src/config.h"
#include "../src/json.h"
#include "../src/key_names.h"
#include "../src/remap_engine.h"

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        ++g_checks;                                                          \
        if (!(cond)) {                                                       \
            ++g_failures;                                                    \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
        }                                                                    \
    } while (0)

constexpr uint16_t VK_F8_ = 0x77;
constexpr uint16_t VK_F9_ = 0x78;
constexpr uint16_t VK_A_ = 0x41;

static void testBasicHoldRelease() {
    RemapEngine e;
    e.setMappings({{VK_F8_, 0, MouseButton::Middle}});

    KeyDecision d = e.onKey(VK_F8_, true, 0);
    CHECK(d.swallow);
    CHECK(d.press == MouseButton::Middle);
    CHECK(d.release == MouseButton::None);
    CHECK(e.isKeyActive(VK_F8_));

    // Auto-repeat: swallowed, no additional presses.
    for (int i = 0; i < 20; ++i) {
        d = e.onKey(VK_F8_, true, 0);
        CHECK(d.swallow);
        CHECK(d.press == MouseButton::None);
        CHECK(d.release == MouseButton::None);
    }

    d = e.onKey(VK_F8_, false, 0);
    CHECK(d.swallow);
    CHECK(d.release == MouseButton::Middle);
    CHECK(d.press == MouseButton::None);
    CHECK(!e.isKeyActive(VK_F8_));

    // A second key-up does nothing and is not swallowed.
    d = e.onKey(VK_F8_, false, 0);
    CHECK(!d.swallow);
    CHECK(d.release == MouseButton::None);
}

static void testUnmappedKeysPassThrough() {
    RemapEngine e;
    e.setMappings({{VK_F8_, 0, MouseButton::Middle}});
    KeyDecision d = e.onKey(VK_F9_, true, 0);
    CHECK(!d.swallow);
    CHECK(d.press == MouseButton::None);
    d = e.onKey(VK_F9_, false, 0);
    CHECK(!d.swallow);
    d = e.onKey(VK_A_, true, Mod::Ctrl);
    CHECK(!d.swallow);
}

static void testDisabled() {
    RemapEngine e;
    e.setMappings({{VK_F8_, 0, MouseButton::Middle}});
    e.setEnabled(false);
    KeyDecision d = e.onKey(VK_F8_, true, 0);
    CHECK(!d.swallow);
    CHECK(d.press == MouseButton::None);
    d = e.onKey(VK_F8_, false, 0);
    CHECK(!d.swallow);
}

static void testDisableWhileHeld() {
    RemapEngine e;
    e.setMappings({{VK_F8_, 0, MouseButton::Middle}});
    e.onKey(VK_F8_, true, 0);
    e.setEnabled(false);
    auto released = e.releaseAll();
    CHECK(released.size() == 1 && released[0] == MouseButton::Middle);
    CHECK(!e.anyActive());

    // The pending key-up must be swallowed (apps never saw the key-down).
    KeyDecision d = e.onKey(VK_F8_, false, 0);
    CHECK(d.swallow);
    CHECK(d.release == MouseButton::None);

    // Next press/release while disabled passes through completely.
    d = e.onKey(VK_F8_, true, 0);
    CHECK(!d.swallow);
    d = e.onKey(VK_F8_, false, 0);
    CHECK(!d.swallow);
}

static void testReleaseAllThenFreshPressWhileDisabled() {
    // Regression: swallow-up flag must be cleared by a new press so the app
    // receives the matching key-up.
    RemapEngine e;
    e.setMappings({{VK_F8_, 0, MouseButton::Middle}});
    e.onKey(VK_F8_, true, 0);
    e.setEnabled(false);
    e.releaseAll();
    KeyDecision d = e.onKey(VK_F8_, true, 0);  // e.g. key-up was lost on the secure desktop
    CHECK(!d.swallow);
    d = e.onKey(VK_F8_, false, 0);
    CHECK(!d.swallow);
}

static void testModifiers() {
    RemapEngine e;
    e.setMappings({
        {VK_F8_, 0, MouseButton::Middle},
        {VK_F8_, Mod::Ctrl, MouseButton::Right},
        {VK_F9_, Mod::Ctrl | Mod::Shift, MouseButton::X1},
    });

    // No modifier -> middle.
    KeyDecision d = e.onKey(VK_F8_, true, 0);
    CHECK(d.press == MouseButton::Middle);
    e.onKey(VK_F8_, false, 0);

    // Ctrl held -> the more specific Ctrl mapping wins.
    d = e.onKey(VK_F8_, true, Mod::Ctrl);
    CHECK(d.press == MouseButton::Right);
    // Releasing Ctrl before the key still releases the right button.
    d = e.onKey(VK_F8_, false, 0);
    CHECK(d.release == MouseButton::Right);

    // Shift held, no Shift-specific mapping -> generic mapping (Shift passes through to the app).
    d = e.onKey(VK_F8_, true, Mod::Shift);
    CHECK(d.press == MouseButton::Middle);
    e.onKey(VK_F8_, false, Mod::Shift);

    // F9 requires Ctrl+Shift.
    d = e.onKey(VK_F9_, true, Mod::Ctrl);
    CHECK(!d.swallow);
    e.onKey(VK_F9_, false, Mod::Ctrl);
    d = e.onKey(VK_F9_, true, Mod::Ctrl | Mod::Shift | Mod::Alt);
    CHECK(d.press == MouseButton::X1);
    d = e.onKey(VK_F9_, false, 0);
    CHECK(d.release == MouseButton::X1);
}

static void testMappingChangedWhileHeld() {
    RemapEngine e;
    e.setMappings({{VK_F8_, 0, MouseButton::Middle}});
    e.onKey(VK_F8_, true, 0);
    e.setMappings({});  // mapping removed while the key is held
    KeyDecision d = e.onKey(VK_F8_, false, 0);
    CHECK(d.release == MouseButton::Middle);
    CHECK(d.swallow);
}

static void testTwoKeysSameButton() {
    RemapEngine e;
    e.setMappings({{VK_F8_, 0, MouseButton::Middle}, {VK_F9_, 0, MouseButton::Middle}});
    KeyDecision a = e.onKey(VK_F8_, true, 0);
    KeyDecision b = e.onKey(VK_F9_, true, 0);
    CHECK(a.press == MouseButton::Middle && b.press == MouseButton::Middle);
    a = e.onKey(VK_F8_, false, 0);
    b = e.onKey(VK_F9_, false, 0);
    CHECK(a.release == MouseButton::Middle && b.release == MouseButton::Middle);
}

static void testMarkSwallowUp() {
    RemapEngine e;
    e.markSwallowUp(VK_A_);
    KeyDecision d = e.onKey(VK_A_, false, 0);
    CHECK(d.swallow);
    d = e.onKey(VK_A_, false, 0);
    CHECK(!d.swallow);
}

static void testInvalidVk() {
    RemapEngine e;
    e.setMappings({{VK_F8_, 0, MouseButton::Middle}});
    KeyDecision d = e.onKey(0, true, 0);
    CHECK(!d.swallow);
    d = e.onKey(300, true, 0);
    CHECK(!d.swallow);
}

static void testJson() {
    json::Value v;
    std::string err;
    CHECK(json::parse("{\"a\": [1, 2.5, -3e2], \"b\": \"x\\u00e9\\n\\\"\", \"c\": true, \"d\": null}", v, err));
    CHECK(v.isObject());
    CHECK(v.find("a") && v.find("a")->items().size() == 3);
    CHECK(v.find("a")->items()[1].asNumber() == 2.5);
    CHECK(v.find("a")->items()[2].asNumber() == -300.0);
    CHECK(v.find("b")->asString() == "x\xC3\xA9\n\"");
    CHECK(v.find("c")->asBool());
    CHECK(v.find("d")->isNull());

    CHECK(json::parse("\"\\ud83d\\ude00\"", v, err));
    CHECK(v.asString() == "\xF0\x9F\x98\x80");

    CHECK(!json::parse("{", v, err));
    CHECK(!json::parse("{\"a\":}", v, err));
    CHECK(!json::parse("[1,]", v, err));
    CHECK(!json::parse("{} x", v, err));
    CHECK(!json::parse("", v, err));
    CHECK(!json::parse("\"\\ud800\"", v, err));

    // Round trip.
    json::Value o = json::Value::makeObject();
    o.set("s", "quote\" backslash\\ tab\t");
    o.set("n", 42);
    json::Value arr = json::Value::makeArray();
    arr.push(true);
    arr.push(json::Value());
    o.set("arr", arr);
    std::string text = json::serialize(o);
    json::Value back;
    CHECK(json::parse(text, back, err));
    CHECK(back.find("s")->asString() == "quote\" backslash\\ tab\t");
    CHECK(back.find("n")->asNumber() == 42);
    CHECK(back.find("arr")->items().size() == 2);

    // BOM is accepted.
    CHECK(json::parse("\xEF\xBB\xBF{}", v, err));

    // Deep nesting is rejected instead of overflowing the stack.
    std::string deep(1000, '[');
    CHECK(!json::parse(deep, v, err));
}

static void testConfigRoundTrip() {
    Config c;
    c.enabled = false;
    c.startWithWindows = true;
    c.closeToTray = false;
    c.ignoreInjectedKeys = false;
    c.trayNoticeShown = true;
    c.mappings = {
        {0x77, 0, MouseButton::Middle},
        {0x78, Mod::Ctrl | Mod::Win, MouseButton::X2},
        {0xA3, Mod::Shift | Mod::Alt, MouseButton::Left},
        {0xFE, 0, MouseButton::Right},  // VK not in the key table
    };
    std::string text = serializeConfig(c);
    Config back;
    std::string err;
    CHECK(parseConfig(text, back, err));
    CHECK(back.enabled == false);
    CHECK(back.startWithWindows == true);
    CHECK(back.closeToTray == false);
    CHECK(back.ignoreInjectedKeys == false);
    CHECK(back.trayNoticeShown == true);
    CHECK(back.mappings.size() == 4);
    for (size_t i = 0; i < c.mappings.size() && i < back.mappings.size(); ++i) CHECK(c.mappings[i] == back.mappings[i]);
}

static void testConfigDefaultsAndValidation() {
    Config c;
    std::string err;
    std::vector<std::string> warnings;

    CHECK(parseConfig("{}", c, err));
    CHECK(c.enabled);
    CHECK(!c.startWithWindows);
    CHECK(c.mappings.size() == 1 && c.mappings[0].vk == 0x77 && c.mappings[0].button == MouseButton::Middle);

    CHECK(parseConfig("{\"mappings\": []}", c, err));
    CHECK(c.mappings.empty());

    // Key by name only, invalid entries skipped, duplicates removed.
    const char* text =
        "{\"mappings\": ["
        "  {\"key\": \"f10\", \"button\": \"x1\"},"
        "  {\"key\": \"NoSuchKey\", \"button\": \"left\"},"
        "  {\"vk\": 999, \"button\": \"left\"},"
        "  {\"vk\": 65, \"button\": \"bogus\"},"
        "  {\"vk\": 121, \"button\": \"right\"},"
        "  {\"vk\": 65, \"modifiers\": [\"ctrl\", \"alt\"], \"button\": \"left\"},"
        "  42"
        "]}";
    warnings.clear();
    CHECK(parseConfig(text, c, err, &warnings));
    CHECK(c.mappings.size() == 2);
    CHECK(c.mappings.size() >= 1 && c.mappings[0].vk == 0x79 && c.mappings[0].button == MouseButton::X1);
    CHECK(c.mappings.size() >= 2 && c.mappings[1].vk == 65 && c.mappings[1].modifiers == (Mod::Ctrl | Mod::Alt));
    CHECK(warnings.size() == 5);

    CHECK(!parseConfig("not json", c, err));
    CHECK(!parseConfig("[1,2]", c, err));
}

static void testKeyTable() {
    CHECK(findKeyByVk(0x77) && std::string(findKeyByVk(0x77)->id) == "F8");
    CHECK(findKeyById("f8") && findKeyById("f8")->vk == 0x77);
    CHECK(findKeyById("LEFTCTRL") && findKeyById("LEFTCTRL")->vk == 0xA2);
    CHECK(keyLabel(0xFE) == "Key 0xFE");
    // Every VK and id is unique.
    const auto& keys = allKeys();
    for (size_t i = 0; i < keys.size(); ++i)
        for (size_t j = i + 1; j < keys.size(); ++j) {
            CHECK(keys[i].vk != keys[j].vk);
            CHECK(std::string(keys[i].id) != keys[j].id);
        }
}

static void testButtonNames() {
    for (MouseButton b : allMouseButtons()) CHECK(mouseButtonFromId(mouseButtonId(b)) == b);
    CHECK(mouseButtonFromId("nope") == MouseButton::None);
    CHECK(modifiersToString(Mod::Ctrl | Mod::Win) == "Ctrl + Win");
    CHECK(modifiersToString(0).empty());
}

int main() {
    testBasicHoldRelease();
    testUnmappedKeysPassThrough();
    testDisabled();
    testDisableWhileHeld();
    testReleaseAllThenFreshPressWhileDisabled();
    testModifiers();
    testMappingChangedWhileHeld();
    testTwoKeysSameButton();
    testMarkSwallowUp();
    testInvalidVk();
    testJson();
    testConfigRoundTrip();
    testConfigDefaultsAndValidation();
    testKeyTable();
    testButtonNames();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
