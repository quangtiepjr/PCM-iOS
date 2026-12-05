#include "TestFramework.h"

#include "core/HidBridgeProtocol.h"
#include "core/HidUsage.h"
#include "core/MappingEngine.h"
#include "core/PointerTracker.h"

using namespace pcm;
using control::TouchCmd;
using control::TouchPhase;

TEST(hid_usage_windows_vk) {
    CHECK_EQ(hid::fromWindowsVk('A', 0x1E), 0x04);
    CHECK_EQ(hid::fromWindowsVk('W', 0x11), 0x1A);
    CHECK_EQ(hid::fromWindowsVk('0', 0x0B), 0x27);
    CHECK_EQ(hid::fromWindowsVk(0x0D, 0x1C), 0x28);         // Enter
    CHECK_EQ(hid::fromWindowsVk(0x0D, 0x11C), 0x58);        // keypad Enter (extended)
    CHECK_EQ(hid::fromWindowsVk(0x10, 0x2A), hid::kLeftShift);
    CHECK_EQ(hid::fromWindowsVk(0x10, 0x36), hid::kRightShift);
    CHECK_EQ(hid::fromWindowsVk(0x11, 0x11D), hid::kRightCtrl);
    CHECK_EQ(hid::fromWindowsVk(0x26, 0x148), hid::kKeyUp);
    CHECK_EQ(hid::fromWindowsVk(0xFF, 0), 0);
}

TEST(hid_usage_names_roundtrip) {
    for (hid::InputCode c : {hid::InputCode{0x1A}, hid::InputCode{0x2C}, hid::kMouseLeft, hid::kWheelDown,
                             hid::InputCode{hid::kLeftShift}}) {
        CHECK_EQ(hid::fromName(hid::name(c)), c);
    }
    CHECK_EQ(hid::fromName("space"), 0x2C);
    CHECK_EQ(hid::fromName("0x00E3"), 0xE3);
    CHECK_EQ(hid::fromName("nonsense"), 0);
}

TEST(bridge_frames_roundtrip_and_resync) {
    auto f1 = bridge::mouseFrame(1, -300, 42, -1, 0);
    auto f2 = bridge::keyboardFrame(0x02, {0x04, 0, 0, 0, 0, 0});
    std::vector<uint8_t> stream = {0x00, 0xA5, 0x13};  // garbage incl. a false sync byte
    stream.insert(stream.end(), f1.begin(), f1.end());
    auto corrupt = bridge::consumerFrame(0x223);
    corrupt[4] ^= 0xFF;  // breaks CRC
    stream.insert(stream.end(), corrupt.begin(), corrupt.end());
    stream.insert(stream.end(), f2.begin(), f2.end());

    bridge::FrameDecoder d;
    d.feed(stream.data(), stream.size());
    bridge::Frame f;
    CHECK(d.next(f));
    CHECK(f.cmd == bridge::Cmd::Mouse);
    CHECK_EQ(f.payload.size(), 7u);
    const int16_t dx = static_cast<int16_t>(f.payload[1] | (f.payload[2] << 8));
    CHECK_EQ(dx, -300);
    CHECK(d.next(f));
    CHECK(f.cmd == bridge::Cmd::Keyboard);
    CHECK_EQ(f.payload[0], 0x02);
    CHECK(!d.next(f));
    CHECK_EQ(d.crcErrors(), 1u);
}

TEST(pointer_tracker_sums_and_steps) {
    control::PointerTracker t;
    control::PointerConfig cfg;
    cfg.widthPt = 400;
    cfg.heightPt = 800;
    cfg.countsPerPoint = 2.0;
    cfg.maxStep = 10;
    cfg.homeStep = 10;
    t.configure(cfg);

    auto steps = t.moveTo(0.5, 0.25);  // includes homing
    bool homingDone = false;
    long afterHomeX = 0, afterHomeY = 0;
    for (const auto& s : steps) {
        CHECK(std::abs(s.first) <= 10);
        CHECK(std::abs(s.second) <= 10);
        if (!homingDone && s.first >= 0 && s.second >= 0) homingDone = true;
        if (homingDone) {
            afterHomeX += s.first;
            afterHomeY += s.second;
        }
    }
    CHECK(homingDone);
    CHECK_EQ(afterHomeX, 400L);  // 200 pt * 2 counts/pt
    CHECK_EQ(afterHomeY, 400L);  // 200 pt * 2
    CHECK_NEAR(t.xPt(), 200.0, 0.01);
    CHECK_NEAR(t.yPt(), 200.0, 0.01);

    auto back = t.moveTo(0.0, 0.25);
    long bx = 0;
    for (const auto& s : back) bx += s.first;
    CHECK_EQ(bx, -400L);
    CHECK_NEAR(t.xPt(), 0.0, 0.01);
}

TEST(pointer_tracker_rehome_policy) {
    control::PointerTracker t;
    control::PointerConfig cfg;
    cfg.rehomeEvery = 2;
    t.configure(cfg);
    t.moveTo(0.1, 0.1);
    CHECK(t.homed());
    CHECK(!t.noteAction());
    CHECK(t.noteAction());
    CHECK(!t.homed());
}

namespace {
struct Recorder {
    std::vector<TouchCmd> cmds;
    mapping::MappingEngine::Sink sink() {
        return [this](const TouchCmd& c) { cmds.push_back(c); };
    }
};
}  // namespace

TEST(mapping_tap_hold_release) {
    mapping::Profile p;
    mapping::Mapping m;
    m.type = mapping::MappingType::Tap;
    m.key = hid::fromName("Space");
    m.point = {0.8f, 0.7f};
    p.mappings.push_back(m);

    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setMaxTouches(1);
    e.setProfile(p);
    CHECK(e.onKey(m.key, true, 0));
    CHECK(e.onKey(m.key, true, 10));  // auto-repeat: consumed, no new touch
    CHECK(e.onKey(m.key, false, 20));
    CHECK(!e.onKey(hid::fromName("Q"), true, 30));
    CHECK_EQ(r.cmds.size(), 2u);
    CHECK(r.cmds[0].phase == TouchPhase::Down);
    CHECK_NEAR(r.cmds[0].p.x, 0.8, 1e-6);
    CHECK(r.cmds[1].phase == TouchPhase::Up);
    CHECK_EQ(e.activeTouches(), 0);
}

TEST(mapping_joystick_diagonal_and_release) {
    mapping::Profile p;
    mapping::Mapping j;
    j.type = mapping::MappingType::Joystick;
    j.point = {0.2f, 0.7f};
    j.radius = 0.1f;
    j.up = hid::fromName("W");
    j.down = hid::fromName("S");
    j.left = hid::fromName("A");
    j.right = hid::fromName("D");
    p.mappings.push_back(j);

    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setAspect(2.0f);  // landscape 2:1
    e.setMaxTouches(2);
    e.setProfile(p);
    e.onKey(j.up, true, 0);      // Down at centre + Move up
    e.onKey(j.right, true, 1);   // Move diagonal
    e.onKey(j.up, false, 2);     // Move right
    e.onKey(j.right, false, 3);  // Up
    CHECK_EQ(r.cmds.size(), 5u);
    CHECK(r.cmds[0].phase == TouchPhase::Down);
    CHECK_NEAR(r.cmds[1].p.y, 0.6, 1e-5);  // straight up by radius
    const double d = 0.1 / std::sqrt(2.0);
    CHECK_NEAR(r.cmds[2].p.x, 0.2 + d / 2.0, 1e-5);  // x scaled by aspect
    CHECK_NEAR(r.cmds[2].p.y, 0.7 - d, 1e-5);
    CHECK_NEAR(r.cmds[3].p.x, 0.2 + 0.1 / 2.0, 1e-5);
    CHECK(r.cmds[4].phase == TouchPhase::Up);
}

TEST(mapping_respects_touch_limit) {
    mapping::Profile p;
    mapping::Mapping a, b;
    a.type = b.type = mapping::MappingType::Tap;
    a.key = hid::fromName("J");
    b.key = hid::fromName("K");
    a.label = "Fire";
    b.label = "Jump";
    p.mappings = {a, b};

    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setMaxTouches(1);  // BLE HID pointer
    e.setProfile(p);
    e.onKey(a.key, true, 0);
    e.onKey(b.key, true, 1);
    CHECK_EQ(r.cmds.size(), 1u);
    auto w = e.takeWarnings();
    CHECK_EQ(w.size(), 1u);
    e.onKey(a.key, false, 2);
    e.onKey(b.key, false, 3);
    e.onKey(b.key, true, 4);  // slot free again
    CHECK_EQ(r.cmds.size(), 3u);
    CHECK_EQ(r.cmds.back().slot, 0);
}

TEST(mapping_swipe_is_scheduled) {
    mapping::Profile p;
    mapping::Mapping s;
    s.type = mapping::MappingType::Swipe;
    s.key = hid::fromName("E");
    s.point = {0.5f, 0.8f};
    s.point2 = {0.5f, 0.2f};
    s.durationMs = 80;
    p.mappings.push_back(s);

    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setMaxTouches(1);
    e.setProfile(p);
    e.onKey(s.key, true, 0);
    CHECK_EQ(r.cmds.size(), 1u);
    e.tick(40'000);
    const size_t mid = r.cmds.size();
    CHECK(mid > 1);
    e.tick(200'000);
    CHECK(r.cmds.back().phase == TouchPhase::Up);
    CHECK_NEAR(r.cmds.back().p.y, 0.2, 1e-6);
    CHECK_EQ(e.activeTouches(), 0);
    CHECK(!e.hasPendingWork());
}

TEST(mapping_repeat_tap) {
    mapping::Profile p;
    mapping::Mapping m;
    m.type = mapping::MappingType::RepeatTap;
    m.key = hid::fromName("F");
    m.point = {0.9f, 0.9f};
    m.intervalMs = 50;
    p.mappings.push_back(m);
    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setMaxTouches(1);
    e.setProfile(p);
    e.onKey(m.key, true, 0);
    for (int64_t t = 0; t <= 160'000; t += 5'000) e.tick(t);
    e.onKey(m.key, false, 160'000);
    for (int64_t t = 160'000; t <= 260'000; t += 5'000) e.tick(t);
    int downs = 0, ups = 0;
    for (const auto& c : r.cmds) {
        downs += c.phase == TouchPhase::Down;
        ups += c.phase == TouchPhase::Up;
    }
    CHECK_EQ(downs, 4);  // t = 0, 50, 100, 150 ms
    CHECK_EQ(ups, 4);
}

TEST(mapping_mouselook_recenters) {
    mapping::Profile p;
    mapping::Mapping m;
    m.type = mapping::MappingType::MouseLook;
    m.point = {0.7f, 0.5f};
    m.radius = 0.05f;
    m.sensitivity = 1.0f;
    p.mappings.push_back(m);
    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setAspect(1.0f);
    e.setMaxTouches(1);
    e.setProfile(p);
    CHECK(!e.onMouseRelative(10, 0, 0));  // not locked yet
    e.setMouseLocked(true);
    CHECK(e.onMouseRelative(10, 0, 0));   // Down + Move
    CHECK_EQ(r.cmds.size(), 2u);
    for (int i = 0; i < 10; ++i) e.onMouseRelative(10, 0, i);  // exceeds radius -> Up/Down recentre
    int ups = 0;
    for (const auto& c : r.cmds) ups += c.phase == TouchPhase::Up;
    CHECK(ups >= 1);
    e.setMouseLocked(false);
    CHECK(r.cmds.back().phase == TouchPhase::Up);
    CHECK_EQ(e.activeTouches(), 0);
}

TEST(pointer_tracker_homing_uses_big_steps) {
    control::PointerTracker t;
    control::PointerConfig cfg;  // defaults: maxStep 24, homeStep 127
    cfg.widthPt = 393;
    cfg.heightPt = 852;
    t.configure(cfg);
    auto steps = t.homeSteps();
    CHECK(steps.size() < 20);  // ~1868 counts / 127
    for (const auto& s : steps) CHECK(s.first < 0 && s.second < 0);
    auto aim = t.moveTo(1.0, 1.0);
    for (const auto& s : aim) CHECK(std::abs(s.first) <= 24 && std::abs(s.second) <= 24);
}

#include "core/KeyboardState.h"

TEST(keyboard_state_6kro) {
    hid::KeyboardState k;
    CHECK(k.set(hid::kLeftShift, true));
    CHECK_EQ(k.modifiers(), 0x02);
    for (uint8_t u = 0x04; u < 0x0B; ++u) k.set(u, true);  // 7 keys, 7th ignored
    CHECK_EQ(k.keys()[5], 0x09);
    CHECK(!k.set(0x04, true));  // already down
    CHECK(k.set(0x05, false));
    CHECK_EQ(k.keys()[0], 0x04);
    CHECK_EQ(k.keys()[1], 0x06);  // packed
    CHECK_EQ(k.keys()[5], 0x00);
    CHECK(k.set(hid::kLeftShift, false));
    k.clear();
    CHECK(k.empty());
}
