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

namespace {
int countPhase(const std::vector<TouchCmd>& v, TouchPhase ph) {
    int n = 0;
    for (const auto& c : v) n += c.phase == ph;
    return n;
}
}  // namespace

TEST(mapping_single_finger_action_borrows_from_joystick) {
    mapping::Profile p;
    mapping::Mapping j, fire;
    j.type = mapping::MappingType::Joystick;
    j.point = {0.2f, 0.7f};
    j.radius = 0.1f;
    j.up = hid::fromName("W");
    j.down = hid::fromName("S");
    j.left = hid::fromName("A");
    j.right = hid::fromName("D");
    fire.type = mapping::MappingType::Tap;
    fire.key = hid::fromName("Space");
    fire.point = {0.9f, 0.6f};
    p.mappings = {j, fire};

    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setAspect(2.0f);
    e.setMaxTouches(1);  // Bluetooth pointer
    e.setProfile(p);
    e.onKey(j.up, true, 0);         // Down + Move (walking)
    e.onKey(fire.key, true, 10);    // joystick lifts, tap goes down
    CHECK_EQ(r.cmds.size(), 4u);
    CHECK(r.cmds[2].phase == TouchPhase::Up);
    CHECK(r.cmds[3].phase == TouchPhase::Down);
    CHECK_NEAR(r.cmds[3].p.x, 0.9, 1e-6);
    CHECK(e.takeWarnings().empty());
    e.onKey(fire.key, false, 20);   // tap lifts, joystick presses again and walks on
    CHECK_EQ(r.cmds.size(), 7u);
    CHECK(r.cmds[4].phase == TouchPhase::Up);
    CHECK(r.cmds[5].phase == TouchPhase::Down);
    CHECK_NEAR(r.cmds[5].p.x, 0.2, 1e-6);
    CHECK(r.cmds[6].phase == TouchPhase::Move);
    CHECK_NEAR(r.cmds[6].p.y, 0.6, 1e-5);
    e.onKey(j.up, false, 30);
    CHECK(r.cmds.back().phase == TouchPhase::Up);
    CHECK_EQ(e.activeTouches(), 0);
}

TEST(mapping_joystick_released_while_lent_does_not_resume) {
    mapping::Profile p;
    mapping::Mapping j, t;
    j.type = mapping::MappingType::Joystick;
    j.point = {0.2f, 0.7f};
    j.up = hid::fromName("W");
    t.type = mapping::MappingType::Tap;
    t.key = hid::fromName("R");
    t.point = {0.8f, 0.8f};
    p.mappings = {j, t};
    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setMaxTouches(1);
    e.setProfile(p);
    e.onKey(j.up, true, 0);
    e.onKey(t.key, true, 1);
    e.onKey(j.up, false, 2);  // released while the tap holds the finger: nothing to send
    const size_t before = r.cmds.size();
    e.onKey(t.key, false, 3);
    CHECK_EQ(r.cmds.size(), before + 1);  // only the tap's Up
    CHECK_EQ(e.activeTouches(), 0);
    CHECK(e.takeWarnings().empty());
}

TEST(mapping_skill_cast_aims_toward_cursor) {
    mapping::Profile p;
    mapping::Mapping s;
    s.type = mapping::MappingType::SkillCast;
    s.key = hid::fromName("Q");
    s.point = {0.8f, 0.8f};
    s.origin = {0.5f, 0.5f};
    s.radius = 0.1f;
    p.mappings.push_back(s);
    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setAspect(1.0f);
    e.setMaxTouches(1);
    e.setProfile(p);
    e.onPointer({0.5f, 0.1f});  // 0.4 above the character = full range, straight up
    e.onKey(s.key, true, 0);
    CHECK_EQ(r.cmds.size(), 2u);  // Down on the button + Move aimed
    CHECK(r.cmds[0].phase == TouchPhase::Down);
    CHECK_NEAR(r.cmds[1].p.x, 0.8, 1e-5);
    CHECK_NEAR(r.cmds[1].p.y, 0.7, 1e-5);
    CHECK(e.onPointer({0.6f, 0.5f}));  // 0.1 to the right = quarter range
    CHECK_NEAR(r.cmds.back().p.x, 0.8 + 0.025, 1e-5);
    CHECK_NEAR(r.cmds.back().p.y, 0.8, 1e-5);
    e.onKey(s.key, false, 10);
    CHECK(r.cmds.back().phase == TouchPhase::Up);
    CHECK_NEAR(r.cmds.back().p.x, 0.825, 1e-5);  // cast where it was aimed
    CHECK_EQ(e.activeTouches(), 0);
    CHECK(!e.onPointer({0.2f, 0.2f}));  // nothing held any more
}

TEST(mapping_move_to_cursor_follows_cursor) {
    mapping::Profile p;
    mapping::Mapping mv;
    mv.type = mapping::MappingType::MoveToCursor;
    mv.key = hid::kMouseRight;
    mv.point = {0.2f, 0.7f};
    mv.origin = {0.5f, 0.5f};
    mv.radius = 0.1f;
    p.mappings.push_back(mv);
    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setAspect(1.0f);
    e.setMaxTouches(1);
    e.setProfile(p);
    e.onPointer({0.9f, 0.5f});
    CHECK(e.onKey(hid::kMouseRight, true, 0));
    CHECK_NEAR(r.cmds.back().p.x, 0.3, 1e-5);  // full radius to the right, distance does not matter
    e.onPointer({0.5f, 0.9f});
    CHECK_NEAR(r.cmds.back().p.x, 0.2, 1e-5);
    CHECK_NEAR(r.cmds.back().p.y, 0.8, 1e-5);
    e.onKey(hid::kMouseRight, false, 5);
    CHECK(r.cmds.back().phase == TouchPhase::Up);
    CHECK_EQ(e.activeTouches(), 0);
}

TEST(mapping_zoom_needs_two_fingers) {
    mapping::Profile p;
    mapping::Mapping z;
    z.type = mapping::MappingType::Zoom;
    z.key = hid::kWheelUp;
    z.key2 = hid::kWheelDown;
    z.point = {0.5f, 0.5f};
    z.radius = 0.2f;
    p.mappings.push_back(z);

    Recorder one;
    mapping::MappingEngine e1;
    e1.setSink(one.sink());
    e1.setMaxTouches(1);
    e1.setProfile(p);
    CHECK(e1.onKey(hid::kWheelUp, true, 0));
    CHECK(one.cmds.empty());
    CHECK_EQ(e1.takeWarnings().size(), 1u);

    Recorder two;
    mapping::MappingEngine e2;
    e2.setSink(two.sink());
    e2.setAspect(1.0f);
    e2.setMaxTouches(2);
    e2.setProfile(p);
    e2.onKey(hid::kWheelUp, true, 0);
    e2.onKey(hid::kWheelUp, false, 0);
    CHECK_EQ(countPhase(two.cmds, TouchPhase::Down), 2);
    CHECK(two.cmds[0].slot != two.cmds[1].slot);
    for (int64_t t = 0; t <= 300'000; t += 10'000) e2.tick(t);
    CHECK_EQ(countPhase(two.cmds, TouchPhase::Up), 2);
    CHECK_NEAR(two.cmds.back().p.x, 0.7, 1e-5);  // fingers spread to the full radius
    CHECK_EQ(e2.activeTouches(), 0);
}

TEST(mapping_macro_runs_steps_in_order) {
    mapping::Profile p;
    mapping::Mapping m;
    m.type = mapping::MappingType::Macro;
    m.key = hid::fromName("X");
    m.steps = {{{0.1f, 0.1f}, 40, 60}, {{0.2f, 0.2f}, 40, 60}, {{0.3f, 0.3f}, 40, 0}};
    p.mappings.push_back(m);
    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setMaxTouches(1);
    e.setProfile(p);
    e.onKey(m.key, true, 0);
    CHECK_EQ(e.activeTouches(), 1);
    for (int64_t t = 0; t <= 400'000; t += 5'000) e.tick(t);
    CHECK_EQ(countPhase(r.cmds, TouchPhase::Down), 3);
    CHECK_EQ(countPhase(r.cmds, TouchPhase::Up), 3);
    CHECK_NEAR(r.cmds[2].p.x, 0.2, 1e-6);  // second Down
    CHECK_EQ(e.activeTouches(), 0);
    CHECK(!e.hasPendingWork());
}

TEST(mapping_free_look_follows_pointer_within_radius) {
    mapping::Profile p;
    mapping::Mapping f;
    f.type = mapping::MappingType::FreeLook;
    f.key = hid::kLeftAlt;
    f.point = {0.8f, 0.3f};
    f.radius = 0.1f;
    p.mappings.push_back(f);
    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setAspect(1.0f);
    e.setMaxTouches(1);
    e.setProfile(p);
    e.onPointer({0.5f, 0.5f});
    e.onKey(hid::kLeftAlt, true, 0);
    CHECK(r.cmds.back().phase == TouchPhase::Down);
    CHECK(e.onPointer({0.55f, 0.5f}));
    CHECK_NEAR(r.cmds.back().p.x, 0.85, 1e-5);
    e.onPointer({0.95f, 0.5f});  // far beyond the radius: clamped
    CHECK_NEAR(r.cmds.back().p.x, 0.9, 1e-5);
    e.onKey(hid::kLeftAlt, false, 5);
    CHECK(r.cmds.back().phase == TouchPhase::Up);
    CHECK_EQ(e.activeTouches(), 0);
}

TEST(mapping_modes_split_mouse_buttons_like_shooting_mode) {
    mapping::Profile p;
    mapping::Mapping fire, look, aim;
    fire.type = mapping::MappingType::Tap;
    fire.key = hid::kMouseLeft;
    fire.point = {0.86f, 0.6f};
    fire.mode = mapping::MappingMode::ShootingOnly;
    aim.type = mapping::MappingType::MouseLook;  // F1 shooting mode camera
    aim.point = {0.6f, 0.4f};
    aim.radius = 0.2f;
    look.type = mapping::MappingType::MouseLook;  // hold right mouse to turn
    look.key = hid::kMouseRight;
    look.hold = true;
    look.mode = mapping::MappingMode::CursorOnly;
    look.point = {0.6f, 0.4f};
    look.radius = 0.2f;
    look.sensitivity = 2.0f;
    look.sensitivityY = 0.5f;
    p.mappings = {fire, aim, look};
    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setAspect(1.0f);
    e.setMaxTouches(2);
    e.setProfile(p);

    // Cursor mode: left click is not a mapped fire button, it goes to the screen.
    CHECK(!e.onKey(hid::kMouseLeft, true, 0));
    CHECK(!e.onKey(hid::kMouseLeft, false, 1));
    CHECK(r.cmds.empty());
    // Hold right mouse and move: the camera turns with X/Y gains.
    CHECK(e.onKey(hid::kMouseRight, true, 2));
    CHECK(e.holdLookActive());
    CHECK(e.onMouseRelative(10, 10, 3));
    CHECK(r.cmds[0].phase == TouchPhase::Down);
    CHECK_NEAR(r.cmds.back().p.x - 0.6, 10 * 0.0012 * 2.0, 1e-5);
    CHECK_NEAR(r.cmds.back().p.y - 0.4, 10 * 0.0012 * 0.5, 1e-5);
    CHECK(e.onKey(hid::kMouseRight, false, 4));
    CHECK(!e.holdLookActive());
    CHECK(r.cmds.back().phase == TouchPhase::Up);
    CHECK_EQ(e.activeTouches(), 0);
    CHECK(!e.onMouseRelative(5, 5, 5));  // not turning any more

    // Shooting mode: left click fires, the mouse aims without holding anything.
    e.setMouseLocked(true);
    const size_t n = r.cmds.size();
    CHECK(e.onKey(hid::kMouseLeft, true, 6));
    CHECK_NEAR(r.cmds[n].p.x, 0.86, 1e-6);
    CHECK(e.onKey(hid::kMouseLeft, false, 7));
    CHECK(e.onMouseRelative(5, 0, 8));
    CHECK(!e.onKey(hid::kMouseRight, true, 9));  // right-hold look is cursor-mode only
    e.onKey(hid::kMouseRight, false, 10);
}

TEST(mapping_release_follows_the_press_owner) {
    mapping::Profile p;
    mapping::Mapping fire;
    fire.type = mapping::MappingType::Tap;
    fire.key = hid::kMouseLeft;
    fire.point = {0.86f, 0.6f};
    fire.mode = mapping::MappingMode::ShootingOnly;
    p.mappings = {fire};
    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setMaxTouches(1);
    e.setProfile(p);
    e.setMouseLocked(true);
    CHECK(e.onKey(hid::kMouseLeft, true, 0));
    e.setMouseLocked(false);  // left shooting mode while still holding fire
    CHECK(e.onKey(hid::kMouseLeft, false, 1));
    CHECK(r.cmds.back().phase == TouchPhase::Up);
    CHECK_EQ(e.activeTouches(), 0);
}

TEST(mapping_exit_shooting_key_requests_unlock) {
    mapping::Profile p;
    mapping::Mapping bag;
    bag.type = mapping::MappingType::Tap;
    bag.key = hid::fromName("Tab");
    bag.point = {0.3f, 0.9f};
    bag.exitShooting = true;
    p.mappings = {bag};
    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setMaxTouches(1);
    e.setProfile(p);
    e.onKey(bag.key, true, 0);
    e.onKey(bag.key, false, 1);
    CHECK(!e.takeUnlockRequest());  // not in shooting mode
    e.setMouseLocked(true);
    e.onKey(bag.key, true, 2);
    CHECK(e.takeUnlockRequest());
    CHECK(!e.takeUnlockRequest());
    e.onKey(bag.key, false, 3);
}

TEST(mapping_invert_y) {
    mapping::Profile p;
    mapping::Mapping aim;
    aim.type = mapping::MappingType::MouseLook;
    aim.point = {0.5f, 0.5f};
    aim.radius = 0.3f;
    aim.invertY = true;
    p.mappings = {aim};
    Recorder r;
    mapping::MappingEngine e;
    e.setSink(r.sink());
    e.setAspect(1.0f);
    e.setMaxTouches(1);
    e.setProfile(p);
    e.setMouseLocked(true);
    e.onMouseRelative(0, 10, 0);
    CHECK(r.cmds.back().p.y < 0.5f);  // mouse down -> finger up
}

TEST(mapping_type_names_roundtrip) {
    using mapping::MappingType;
    CHECK(mapping::mappingModeFromString(mapping::toString(mapping::MappingMode::ShootingOnly)) ==
          mapping::MappingMode::ShootingOnly);
    CHECK(mapping::mappingModeFromString("cursor") == mapping::MappingMode::CursorOnly);
    CHECK(mapping::mappingModeFromString("") == mapping::MappingMode::Always);
    for (MappingType t : {MappingType::Tap, MappingType::RepeatTap, MappingType::Swipe, MappingType::Joystick,
                          MappingType::MouseLook, MappingType::FreeLook, MappingType::SkillCast,
                          MappingType::MoveToCursor, MappingType::Zoom, MappingType::Macro})
        CHECK(mapping::mappingTypeFromString(mapping::toString(t)) == t);
    CHECK(mapping::mappingTypeFromString("dpad") == MappingType::Joystick);
}

TEST(hid_short_names) {
    CHECK(hid::shortName(hid::kMouseLeft) == "LMB");
    CHECK(hid::shortName(hid::kLeftShift) == "Shift");
    CHECK(hid::shortName(hid::fromName("Space")) == "Space");
    CHECK(hid::shortName(hid::fromName("W")) == "W");
    CHECK(hid::shortName(hid::kKeyUp) == "\xE2\x86\x91");
    CHECK(hid::shortName(0).empty());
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
