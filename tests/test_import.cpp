// Emulator key-map import (BlueStacks / LDPlayer / QtScrcpy). Needs Qt Core, so
// it is built with the Windows app (easymirror_import_tests).
#include <QByteArray>
#include <QString>

#include "TestFramework.h"
#include "core/KeyMap.h"
#include "mapping/EmulatorImport.h"

using namespace pcm;
using mapping::MappingMode;
using mapping::MappingType;

namespace {
const mapping::Mapping* find(const mapping::Profile& p, MappingType t, hid::InputCode key = 0) {
    for (const auto& m : p.mappings)
        if (m.type == t && (!key || m.key == key)) return &m;
    return nullptr;
}

// Shaped like a BlueStacks 5 export (UTF-8 BOM, "$type" names, percent coordinates).
const char kBlueStacks[] = "\xEF\xBB\xBF" R"({
  "MetaData": {"ParserVersion": 17, "Comment": ""},
  "ControlSchemes": [
    {"Name": "Classic", "Selected": false, "GameControls": [
      {"$type": "Tap, Bluestacks", "Type": "Tap", "X": 90.0, "Y": 80.0, "Key": "Space"}
    ]},
    {"Name": "Smart", "Selected": true, "GameControls": [
      {"$type": "Dpad, Bluestacks", "X": 15.0, "Y": 70.0, "XRadius": 6.0,
       "KeyUp": "W", "KeyDown": "S", "KeyLeft": "A", "KeyRight": "D"},
      {"$type": "Pan, Bluestacks", "X": 60.0, "Y": 40.0, "KeyStartStop": "F1",
       "Sensitivity": 1.5, "SensitivityRatioY": 0.5,
       "KeyAction": "MouseLButton", "LButtonX": 85.0, "LButtonY": 60.0,
       "KeyLookAround": "Alt", "LookAroundX": 75.0, "LookAroundY": 30.0, "IsLookAroundEnabled": true},
      {"$type": "Tap, Bluestacks", "X": 92.0, "Y": 45.0, "Key": "MouseRButton"},
      {"$type": "Tap, Bluestacks", "X": 50.0, "Y": 90.0, "Key": "Oem3"},
      {"$type": "TapRepeat, Bluestacks", "X": 80.0, "Y": 75.0, "Key": "F", "Count": 5, "Delay": 20},
      {"$type": "MOBASkill, Bluestacks", "X": 88.0, "Y": 70.0, "OriginX": 50.0, "OriginY": 55.0,
       "XRadius": 5.0, "KeyActivate": "Q"},
      {"$type": "Swipe, Bluestacks", "X1": 50.0, "Y1": 50.0, "X2": 50.0, "Y2": 20.0, "Key": "Up"},
      {"$type": "Script, Bluestacks", "Key": "G", "Commands": ["tap 10 10", "wait 100", "tap 20 20"]},
      {"$type": "State, Bluestacks", "Key": "Tab"},
      {"$type": "Tap, Bluestacks", "X": 10.0, "Y": 10.0, "Key": "Alt + E"}
    ]}
  ],
  "Strings": {}
})";

// Shaped like an LDPlayer 9 .kmp export (0..10000 coordinates, Windows VK codes).
const char kLdPlayer[] = R"({
  "configInfo": {"resolutionPattern": {"width": 1600, "height": 900}},
  "keyboardConfig": {"mouseCenter": {"x": 5000, "y": 5000}},
  "keyboardMappings": [
    {"class": "ClassKeyboardDisc", "data": {"origin": {"x": 1500, "y": 7000}, "radius": 600,
      "upKey": 87, "downKey": 83, "leftKey": 65, "rightKey": 68}},
    {"class": "ClassKeyboardPoint", "data": {"key": 32, "point": {"x": 9000, "y": 8000}, "type": 0}},
    {"class": "ClassKeyboardPoint", "data": {"key": 70, "point": {"x": 8000, "y": 7000}, "type": 1,
      "downDuration": 30, "upDuration": 40}},
    {"class": "ClassKeyboardPoint", "data": {"key": 16, "point": {"x": 7000, "y": 9000}, "type": 0}},
    {"class": "ClassMouseDisc", "data": {"key": 81, "origin": {"x": 8500, "y": 6500}, "radius": 500}},
    {"class": "ClassKeyboardCurve", "data": {"key": 69, "curve": [
      {"x": 5000, "y": 5000, "timing": 0}, {"x": 5000, "y": 2000, "timing": 200}]}},
    {"class": "ClassKeyboardMacros", "data": {"key": 192, "macros": "type=mouse-lock"}},
    {"class": "ClassKeyboardSomethingNew", "data": {}}
  ]
})";

// Shaped like QtScrcpy's keymap JSON.
const char kQtScrcpy[] = R"({
  "switchKey": "Key_QuoteLeft",
  "mouseMoveMap": {"startPos": {"x": 0.57, "y": 0.26}, "speedRatioX": 1.5, "speedRatioY": 3.0,
    "smallEyes": {"type": "KMT_CLICK", "key": "Key_Alt", "pos": {"x": 0.8, "y": 0.3}}},
  "keyMapNodes": [
    {"comment": "Steer", "type": "KMT_STEER_WHEEL", "centerPos": {"x": 0.16, "y": 0.75},
     "leftOffset": 0.1, "rightOffset": 0.1, "upOffset": 0.27, "downOffset": 0.2,
     "leftKey": "Key_A", "rightKey": "Key_D", "upKey": "Key_W", "downKey": "Key_S"},
    {"comment": "Fire", "type": "KMT_CLICK", "key": "LeftButton", "pos": {"x": 0.86, "y": 0.72}, "switchMap": false},
    {"comment": "Bag", "type": "KMT_CLICK", "key": "Key_Tab", "pos": {"x": 0.07, "y": 0.9}, "switchMap": true},
    {"comment": "Double", "type": "KMT_CLICK_TWICE", "key": "Key_R", "pos": {"x": 0.7, "y": 0.5}},
    {"comment": "Multi", "type": "KMT_CLICK_MULTI", "key": "Key_X", "clickNodes": [
      {"delay": 0, "pos": {"x": 0.1, "y": 0.1}}, {"delay": 120, "pos": {"x": 0.2, "y": 0.2}}]},
    {"comment": "Drag", "type": "KMT_DRAG", "key": "Key_V", "startPos": {"x": 0.5, "y": 0.5}, "endPos": {"x": 0.5, "y": 0.2}},
    {"comment": "Gamepad", "type": "KMT_GAMEPAD", "key": "Key_P"}
  ]
})";
}  // namespace

TEST(import_convert_x_keeps_edges) {
    const double src = 16.0 / 9.0, dst = 19.5 / 9.0;
    CHECK_NEAR(importer::convertX(0.5f, src, dst), 0.5, 1e-6);
    CHECK_NEAR(importer::convertX(0.f, src, dst), 0.0, 1e-6);
    CHECK_NEAR(importer::convertX(1.f, src, dst), 1.0, 1e-6);
    // A button 10% of the emulator's width from the left edge stays as far (in
    // picture heights) from the left edge on the wider iPhone.
    CHECK_NEAR(importer::convertX(0.1f, src, dst) * dst, 0.1 * src, 1e-4);
    CHECK_NEAR((1.0 - importer::convertX(0.9f, src, dst)) * dst, 0.1 * src, 1e-4);
    // Monotonic across the blend zones.
    float prev = -1.f;
    for (int i = 0; i <= 100; ++i) {
        const float x = importer::convertX(static_cast<float>(i) / 100.f, src, dst);
        CHECK(x >= prev);
        prev = x;
    }
    CHECK_NEAR(importer::convertX(0.3f, 2.0, 2.0), 0.3, 1e-6);  // same shape: unchanged
}

TEST(import_key_names) {
    CHECK(importer::keyFromBlueStacks("MouseRButton") == hid::kMouseRight);
    CHECK(importer::keyFromBlueStacks("Oem3") == hid::fromName("Grave"));
    CHECK(importer::keyFromBlueStacks("Alt") == hid::kLeftAlt);
    CHECK(importer::keyFromBlueStacks("W") == hid::fromName("W"));
    CHECK(importer::keyFromBlueStacks("D1") == hid::fromName("1"));
    CHECK(importer::keyFromBlueStacks("Alt + E") == 0);
    CHECK(importer::keyFromBlueStacks("GamepadA") == 0);
    CHECK(importer::keyFromWindowsVk(87) == hid::fromName("W"));
    CHECK(importer::keyFromWindowsVk(16) == hid::kLeftShift);
    CHECK(importer::keyFromWindowsVk(2) == hid::kMouseRight);
    CHECK(importer::keyFromQt("Key_QuoteLeft") == hid::fromName("Grave"));
    CHECK(importer::keyFromQt("LeftButton") == hid::kMouseLeft);
    CHECK(importer::keyFromQt("Key_W") == hid::fromName("W"));
    CHECK(importer::gameNameFromPackage("com.dts.freefireth") == QStringLiteral("Free Fire"));
}

TEST(import_bluestacks_cfg) {
    const auto r = importer::importData(QByteArray(kBlueStacks), "com.tencent.ig.cfg", 19.5 / 9.0);
    CHECK(r.error.isEmpty());
    CHECK(r.format == QStringLiteral("BlueStacks"));
    CHECK(r.schemes.size() == 2);
    CHECK(r.selected == 1);
    const auto& s = r.schemes[1];
    CHECK(s.profile.name == "PUBG Mobile - Smart");
    CHECK(s.profile.lockKey == hid::fromName("F1"));

    const auto* dpad = find(s.profile, MappingType::Joystick);
    CHECK(dpad && dpad->up == hid::fromName("W") && dpad->right == hid::fromName("D"));
    CHECK(dpad && dpad->radius > 0.08f && dpad->radius < 0.14f);  // 6% of a 16:9 width

    const auto* aim = find(s.profile, MappingType::MouseLook);
    CHECK(aim && !aim->hold && aim->key == 0);
    CHECK(aim && std::fabs(aim->sensitivity - 1.5f) < 1e-4f && std::fabs(aim->sensitivityY - 0.75f) < 1e-4f);
    const auto* turn = find(s.profile, MappingType::MouseLook, hid::kMouseRight);
    CHECK(turn && turn->hold && turn->mode == MappingMode::CursorOnly);

    const auto* fire = find(s.profile, MappingType::Tap, hid::kMouseLeft);
    CHECK(fire && fire->mode == MappingMode::ShootingOnly);
    const auto* scope = find(s.profile, MappingType::Tap, hid::kMouseRight);
    CHECK(scope && scope->mode == MappingMode::ShootingOnly);
    const auto* grave = find(s.profile, MappingType::Tap, hid::fromName("Grave"));
    CHECK(grave && grave->mode == MappingMode::Always);
    CHECK(find(s.profile, MappingType::FreeLook, hid::kLeftAlt) != nullptr);

    const auto* rep = find(s.profile, MappingType::RepeatTap);
    CHECK(rep && rep->intervalMs == 40);
    const auto* skill = find(s.profile, MappingType::SkillCast, hid::fromName("Q"));
    CHECK(skill && std::fabs(skill->origin.y - 0.55f) < 1e-4f);
    const auto* swipe = find(s.profile, MappingType::Swipe);
    CHECK(swipe && std::fabs(swipe->point2.y - 0.2f) < 1e-4f);
    const auto* macro = find(s.profile, MappingType::Macro);
    CHECK(macro && macro->steps.size() == 2 && macro->steps[0].delayMs >= 100);

    CHECK(!s.skipped.isEmpty());  // State + "Alt + E"
    // Right-hand fire button: kept the same distance from the right edge.
    CHECK(fire && (1.0 - fire->point.x) * (19.5 / 9.0) > 0.15 * (16.0 / 9.0) - 1e-3);
}

TEST(import_ldplayer_kmp) {
    const auto r = importer::importData(QByteArray(kLdPlayer), "com.dts.freefireth_1600x900.kmp", 19.5 / 9.0);
    CHECK(r.error.isEmpty());
    CHECK(r.format == QStringLiteral("LDPlayer"));
    CHECK(r.schemes.size() == 1);
    const auto& p = r.schemes[0].profile;
    CHECK(p.name == "Free Fire");
    CHECK(p.lockKey == hid::fromName("Grave"));
    const auto* stick = find(p, MappingType::Joystick);
    CHECK(stick && stick->left == hid::fromName("A") && std::fabs(stick->point.y - 0.7f) < 1e-4f);
    CHECK(find(p, MappingType::Tap, hid::fromName("Space")) != nullptr);
    CHECK(find(p, MappingType::Tap, hid::kLeftShift) != nullptr);
    const auto* rep = find(p, MappingType::RepeatTap, hid::fromName("F"));
    CHECK(rep && rep->intervalMs == 70);
    const auto* skill = find(p, MappingType::SkillCast, hid::fromName("Q"));
    CHECK(skill && std::fabs(skill->origin.x - 0.5f) < 1e-4f);
    const auto* swipe = find(p, MappingType::Swipe, hid::fromName("E"));
    CHECK(swipe && swipe->durationMs == 200);
    CHECK(r.schemes[0].skipped.size() == 1);
}

TEST(import_qtscrcpy_json) {
    const auto r = importer::importData(QByteArray(kQtScrcpy), "pubg_keymap.json", 19.5 / 9.0);
    CHECK(r.error.isEmpty());
    CHECK(r.format == QStringLiteral("QtScrcpy"));
    const auto& p = r.schemes[0].profile;
    CHECK(p.lockKey == hid::fromName("Grave"));
    const auto* aim = find(p, MappingType::MouseLook);
    CHECK(aim && aim->sensitivity > aim->sensitivityY);  // smaller speedRatio = faster
    CHECK(aim && std::fabs(aim->point.x - 0.57f) < 1e-4f);  // made on a phone: no remap
    CHECK(find(p, MappingType::FreeLook, hid::kLeftAlt) != nullptr);
    const auto* stick = find(p, MappingType::Joystick);
    CHECK(stick && stick->up == hid::fromName("W"));
    const auto* fire = find(p, MappingType::Tap, hid::kMouseLeft);
    CHECK(fire && fire->mode == MappingMode::ShootingOnly);
    const auto* bag = find(p, MappingType::Tap, hid::fromName("Tab"));
    CHECK(bag && bag->exitShooting);
    const auto* twice = find(p, MappingType::Macro, hid::fromName("R"));
    CHECK(twice && twice->steps.size() == 2);
    const auto* multi = find(p, MappingType::Macro, hid::fromName("X"));
    CHECK(multi && multi->steps.size() == 2 && multi->steps[0].delayMs == 120);
    CHECK(find(p, MappingType::Swipe, hid::fromName("V")) != nullptr);
    CHECK(r.schemes[0].skipped.size() == 1);
}

TEST(import_rejects_unknown_files) {
    CHECK(!importer::importData(QByteArray("{\"foo\": 1}"), "x.json", 2.0).error.isEmpty());
    CHECK(!importer::importData(QByteArray("not json"), "x.cfg", 2.0).error.isEmpty());
}
