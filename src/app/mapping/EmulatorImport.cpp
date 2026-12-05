#include "EmulatorImport.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace pcm::importer {

using mapping::Mapping;
using mapping::MappingMode;
using mapping::MappingType;

namespace {
constexpr double kEmulatorAspect = 16.0 / 9.0;  // BlueStacks / LDPlayer default screens

float clamp01(double v) { return static_cast<float>(std::clamp(v, 0.0, 1.0)); }

struct Ctx {
    double src = kEmulatorAspect;
    double dst = 19.5 / 9.0;
    control::NormPoint pt(double x01, double y01) const {
        return {convertX(clamp01(x01), src, dst), clamp01(y01)};
    }
    // A radius given as a fraction of the emulator's width, in picture heights.
    float widthRadius(double fractionOfWidth, float fallback) const {
        if (!(fractionOfWidth > 0)) return fallback;
        return static_cast<float>(std::clamp(fractionOfWidth * src, 0.03, 0.35));
    }
};

QString str(const QJsonObject& o, const char* key) { return o.value(QLatin1String(key)).toString(); }
double num(const QJsonObject& o, const char* key, double def = 0) { return o.value(QLatin1String(key)).toDouble(def); }

void finish(Scheme& s, Mapping m) {
    s.profile.mappings.push_back(std::move(m));
    ++s.converted;
}

// ---------------------------------------------------------------- BlueStacks
QString bsType(const QJsonObject& c) {
    QString t = str(c, "Type");
    if (t.isEmpty()) t = str(c, "$type").section(',', 0, 0).trimmed();
    return t;
}

QString bsLabel(const QJsonObject& c, const char* guidanceKey) {
    const QJsonValue g = c.value(QLatin1String("Guidance"));
    if (g.isObject()) {
        const QString s = g.toObject().value(QLatin1String(guidanceKey)).toString();
        if (!s.isEmpty()) return s;
    }
    return {};
}

void convertBlueStacksScheme(const QJsonObject& scheme, const Ctx& cx, Scheme& out) {
    const QJsonArray controls = scheme.value(QLatin1String("GameControls")).toArray();
    bool shooter = false;
    for (const QJsonValue& v : controls)
        if (bsType(v.toObject()) == QLatin1String("Pan")) shooter = true;

    QHash<QString, int> skipped;
    auto skip = [&](const QString& what) { skipped[what]++; };

    for (const QJsonValue& v : controls) {
        const QJsonObject c = v.toObject();
        const QString type = bsType(c);
        const auto p = cx.pt(num(c, "X") / 100.0, num(c, "Y") / 100.0);
        Mapping m;
        m.point = p;
        if (type == QLatin1String("Tap") || type == QLatin1String("TapRepeat")) {
            m.key = keyFromBlueStacks(str(c, "Key"));
            if (!m.key) {
                skip(QStringLiteral("%1 không có phím bàn phím/chuột").arg(type));
                continue;
            }
            m.label = bsLabel(c, "Key").toStdString();
            if (type == QLatin1String("TapRepeat")) {
                m.type = MappingType::RepeatTap;
                m.intervalMs = std::max(40, static_cast<int>(num(c, "Delay", 80)));
            }
            // In BlueStacks' shooting mode, mouse-button taps fire/scope; with the
            // cursor free they are ordinary clicks on the screen.
            if (shooter && (m.key == hid::kMouseLeft || m.key == hid::kMouseRight)) m.mode = MappingMode::ShootingOnly;
            finish(out, m);
        } else if (type == QLatin1String("Dpad")) {
            m.type = MappingType::Joystick;
            m.up = keyFromBlueStacks(str(c, "KeyUp"));
            m.down = keyFromBlueStacks(str(c, "KeyDown"));
            m.left = keyFromBlueStacks(str(c, "KeyLeft"));
            m.right = keyFromBlueStacks(str(c, "KeyRight"));
            if (!m.up && !m.down && !m.left && !m.right) {
                skip(QStringLiteral("D-pad chỉ cho tay cầm"));
                continue;
            }
            m.radius = cx.widthRadius(num(c, "XRadius") / 100.0, 0.12f);
            m.label = "Di chuyển";
            finish(out, m);
        } else if (type == QLatin1String("Pan")) {
            m.type = MappingType::MouseLook;
            m.label = "Ngắm / camera";
            m.radius = 0.18f;
            const double sens = std::clamp(num(c, "Sensitivity", 1.0), 0.1, 10.0);
            m.sensitivity = static_cast<float>(sens);
            m.sensitivityY = static_cast<float>(std::clamp(sens * num(c, "SensitivityRatioY", 1.0), 0.1, 10.0));
            const hid::InputCode startStop = keyFromBlueStacks(str(c, "KeyStartStop"));
            if (startStop) out.profile.lockKey = startStop;
            finish(out, m);

            Mapping turn = m;  // hold right mouse to turn with the cursor free (easyMirror extra)
            turn.label = "Xoay camera (giữ chuột phải)";
            turn.key = hid::kMouseRight;
            turn.hold = true;
            turn.mode = MappingMode::CursorOnly;
            finish(out, turn);

            const hid::InputCode action = keyFromBlueStacks(str(c, "KeyAction"));
            if (action && c.contains(QLatin1String("LButtonX"))) {
                Mapping fire;
                fire.label = "Bắn";
                fire.key = action;
                fire.point = cx.pt(num(c, "LButtonX") / 100.0, num(c, "LButtonY") / 100.0);
                fire.mode = MappingMode::ShootingOnly;
                finish(out, fire);
            }
            const hid::InputCode lookAround = keyFromBlueStacks(str(c, "KeyLookAround"));
            if (lookAround && c.value(QLatin1String("IsLookAroundEnabled")).toBool(true) &&
                c.contains(QLatin1String("LookAroundX"))) {
                Mapping fl;
                fl.type = MappingType::FreeLook;
                fl.label = "Nhìn tự do";
                fl.key = lookAround;
                fl.point = cx.pt(num(c, "LookAroundX") / 100.0, num(c, "LookAroundY") / 100.0);
                fl.radius = 0.12f;
                finish(out, fl);
            }
        } else if (type == QLatin1String("MOBASkill")) {
            m.type = MappingType::SkillCast;
            m.key = keyFromBlueStacks(str(c, "KeyActivate"));
            if (!m.key) m.key = keyFromBlueStacks(str(c, "Key"));
            if (!m.key) {
                skip(QStringLiteral("MOBASkill chỉ cho tay cầm"));
                continue;
            }
            m.origin = cx.pt(num(c, "OriginX", 50) / 100.0, num(c, "OriginY", 50) / 100.0);
            m.radius = cx.widthRadius(num(c, "XRadius") / 100.0, 0.11f);
            m.label = bsLabel(c, "KeyActivate").toStdString();
            finish(out, m);
        } else if (type == QLatin1String("MOBADpad")) {
            m.type = MappingType::MoveToCursor;
            m.key = keyFromBlueStacks(str(c, "KeyMove"));
            if (!m.key) m.key = keyFromBlueStacks(str(c, "Key"));
            if (!m.key) m.key = hid::kMouseRight;
            m.origin = cx.pt(num(c, "OriginX", 50) / 100.0, num(c, "OriginY", 50) / 100.0);
            m.radius = cx.widthRadius(num(c, "XRadius") / 100.0, 0.12f);
            m.label = "Chạy theo chuột";
            finish(out, m);
        } else if (type == QLatin1String("Swipe")) {
            m.type = MappingType::Swipe;
            m.key = keyFromBlueStacks(str(c, "Key"));
            if (!m.key) {
                skip(QStringLiteral("Swipe không có phím"));
                continue;
            }
            m.point = cx.pt(num(c, "X1") / 100.0, num(c, "Y1") / 100.0);
            m.point2 = cx.pt(num(c, "X2") / 100.0, num(c, "Y2") / 100.0);
            m.durationMs = 120;
            m.label = bsLabel(c, "Key").toStdString();
            finish(out, m);
        } else if (type == QLatin1String("FreeLook")) {
            m.type = MappingType::FreeLook;
            m.key = keyFromBlueStacks(str(c, "Key"));
            if (!m.key) {
                skip(QStringLiteral("FreeLook không có phím"));
                continue;
            }
            m.radius = 0.12f;
            m.sensitivity = m.sensitivityY = static_cast<float>(std::clamp(num(c, "Sensitivity", 1.0), 0.1, 10.0));
            m.label = "Nhìn tự do";
            finish(out, m);
        } else if (type == QLatin1String("Zoom")) {
            m.type = MappingType::Zoom;
            m.key = keyFromBlueStacks(str(c, "KeyIn"));
            m.key2 = keyFromBlueStacks(str(c, "KeyOut"));
            if (!m.key) m.key = hid::kWheelUp;
            if (!m.key2) m.key2 = hid::kWheelDown;
            m.radius = 0.15f;
            m.label = "Zoom";
            finish(out, m);
        } else if (type == QLatin1String("Script")) {
            m.type = MappingType::Macro;
            m.key = keyFromBlueStacks(str(c, "Key"));
            static const QRegularExpression ws(QStringLiteral("\\s+"));
            for (const QJsonValue& cmd : c.value(QLatin1String("Commands")).toArray()) {
                const QStringList f = cmd.toString().trimmed().split(ws, Qt::SkipEmptyParts);
                if (f.size() >= 3 && f[0].compare(QLatin1String("tap"), Qt::CaseInsensitive) == 0) {
                    mapping::MacroStep st;
                    st.p = cx.pt(f[1].toDouble() / 100.0, f[2].toDouble() / 100.0);
                    st.holdMs = 40;
                    st.delayMs = 0;
                    m.steps.push_back(st);
                } else if (f.size() >= 2 && f[0].compare(QLatin1String("wait"), Qt::CaseInsensitive) == 0 &&
                           !m.steps.empty()) {
                    m.steps.back().delayMs += std::max(0, static_cast<int>(f[1].toDouble()));
                }
            }
            if (!m.key || m.steps.empty()) {
                skip(QStringLiteral("Script dùng lệnh không hỗ trợ"));
                continue;
            }
            for (auto& st : m.steps) st.delayMs = std::max(st.delayMs, 30);
            m.point = m.steps.front().p;
            m.label = "Script";
            finish(out, m);
        } else {
            skip(type.isEmpty() ? QStringLiteral("không rõ loại") : type);
        }
    }
    for (auto it = skipped.cbegin(); it != skipped.cend(); ++it)
        out.skipped << (it.value() > 1 ? QStringLiteral("%1 ×%2").arg(it.key()).arg(it.value()) : it.key());
}

Result importBlueStacks(const QJsonObject& root, const QString& baseName, double dst) {
    Result r;
    r.format = QStringLiteral("BlueStacks");
    Ctx cx;
    cx.dst = dst;
    const QString game = gameNameFromPackage(baseName);
    const QJsonArray schemes = root.value(QLatin1String("ControlSchemes")).toArray();
    for (int i = 0; i < schemes.size(); ++i) {
        const QJsonObject sc = schemes[i].toObject();
        Scheme s;
        const QString schemeName = str(sc, "Name");
        s.profile.name = (schemes.size() > 1 && !schemeName.isEmpty() ? game + " - " + schemeName : game).toStdString();
        s.profile.appHint = QStringLiteral("Nhập từ BlueStacks (%1)").arg(baseName).toStdString();
        s.profile.landscape = true;
        convertBlueStacksScheme(sc, cx, s);
        if (sc.value(QLatin1String("Selected")).toBool()) r.selected = static_cast<int>(r.schemes.size());
        r.schemes.push_back(std::move(s));
    }
    if (r.schemes.isEmpty()) r.error = QStringLiteral("Tệp BlueStacks không có control scheme nào");
    return r;
}

// ------------------------------------------------------------------ LDPlayer
control::NormPoint ldPoint(const Ctx& cx, const QJsonObject& p) {
    return cx.pt(num(p, "x") / 10000.0, num(p, "y") / 10000.0);
}

Result importLdPlayer(const QJsonObject& root, const QString& baseName, double dst) {
    Result r;
    r.format = QStringLiteral("LDPlayer");
    Ctx cx;
    cx.dst = dst;
    const QJsonObject res = root.value(QLatin1String("configInfo")).toObject().value(QLatin1String("resolutionPattern")).toObject();
    const double w = num(res, "width"), h = num(res, "height");
    if (w > 0 && h > 0) cx.src = std::max(w, h) / std::min(w, h);
    const QJsonObject kc = root.value(QLatin1String("keyboardConfig")).toObject();
    const QJsonObject center = kc.value(QLatin1String("mouseCenter")).toObject();
    const control::NormPoint hero = center.isEmpty() ? cx.pt(0.5, 0.5) : ldPoint(cx, center);

    Scheme s;
    // "com.supercell.brawlstars_1920x1080(smart)" -> package part
    const QString pkg = baseName.section('_', 0, 0);
    s.profile.name = gameNameFromPackage(pkg).toStdString();
    s.profile.appHint = QStringLiteral("Nhập từ LDPlayer (%1)").arg(baseName).toStdString();
    QHash<QString, int> skipped;

    for (const QJsonValue& v : root.value(QLatin1String("keyboardMappings")).toArray()) {
        const QJsonObject e = v.toObject();
        const QString cls = str(e, "class");
        const QJsonObject d = e.value(QLatin1String("data")).toObject();
        Mapping m;
        if (cls == QLatin1String("ClassKeyboardPoint")) {
            m.key = keyFromWindowsVk(static_cast<int>(num(d, "key")));
            m.point = ldPoint(cx, d.value(QLatin1String("point")).toObject());
            if (static_cast<int>(num(d, "type")) == 1) {  // continuous clicking
                m.type = MappingType::RepeatTap;
                m.intervalMs = std::max(40, static_cast<int>(num(d, "downDuration") + num(d, "upDuration")));
            }
        } else if (cls == QLatin1String("ClassKeyboardDisc")) {
            m.type = MappingType::Joystick;
            m.point = ldPoint(cx, d.value(QLatin1String("origin")).toObject());
            m.radius = cx.widthRadius(num(d, "radius") / 10000.0, 0.12f);
            m.up = keyFromWindowsVk(static_cast<int>(num(d, "upKey")));
            m.down = keyFromWindowsVk(static_cast<int>(num(d, "downKey")));
            m.left = keyFromWindowsVk(static_cast<int>(num(d, "leftKey")));
            m.right = keyFromWindowsVk(static_cast<int>(num(d, "rightKey")));
            m.label = "Di chuyển";
            if (!m.up && !m.down && !m.left && !m.right) {
                skipped[cls]++;
                continue;
            }
            finish(s, m);
            continue;
        } else if (cls == QLatin1String("ClassMouseDisc")) {
            m.type = MappingType::SkillCast;
            m.key = keyFromWindowsVk(static_cast<int>(num(d, "key")));
            m.point = ldPoint(cx, d.value(QLatin1String("origin")).toObject());
            m.radius = cx.widthRadius(num(d, "radius") / 10000.0, 0.11f);
            m.origin = hero;
        } else if (cls == QLatin1String("ClassKeyboardCurve")) {
            m.key = keyFromWindowsVk(static_cast<int>(num(d, "key")));
            const QJsonArray curve = d.value(QLatin1String("curve")).toArray();
            if (curve.isEmpty()) {
                skipped[cls]++;
                continue;
            }
            const QJsonObject a = curve.first().toObject(), b = curve.last().toObject();
            m.point = ldPoint(cx, a);
            m.point2 = ldPoint(cx, b);
            const bool moves = std::fabs(m.point.x - m.point2.x) > 0.01f || std::fabs(m.point.y - m.point2.y) > 0.01f;
            if (moves) {
                m.type = MappingType::Swipe;
                m.durationMs = std::clamp(static_cast<int>(num(b, "timing") - num(a, "timing")), 30, 2000);
            }
        } else if (cls == QLatin1String("ClassKeyboardMacros")) {
            const hid::InputCode k = keyFromWindowsVk(static_cast<int>(num(d, "key")));
            if (str(d, "macros").contains(QLatin1String("mouse-lock")) && k) {
                s.profile.lockKey = k;  // LDPlayer's "mouse lock" key = shooting mode
                ++s.converted;
            } else {
                skipped[QStringLiteral("Macro LDPlayer (%1)").arg(str(d, "macros").section('=', 1).trimmed())]++;
            }
            continue;
        } else if (cls == QLatin1String("ClassKeyboardRecord")) {
            m.type = MappingType::Macro;
            m.key = keyFromWindowsVk(static_cast<int>(num(d, "key")));
            const QJsonArray ops =
                QJsonDocument::fromJson(str(d, "recordData").toUtf8()).object().value(QLatin1String("operations")).toArray();
            double lastDown = -1;
            for (const QJsonValue& ov : ops) {
                const QJsonObject op = ov.toObject();
                for (const QJsonValue& pv : op.value(QLatin1String("points")).toArray()) {
                    const QJsonObject pt = pv.toObject();
                    if (static_cast<int>(num(pt, "state")) != 1) continue;  // finger down events only
                    const double t = num(op, "timing");
                    if (!m.steps.empty() && lastDown >= 0)
                        m.steps.back().delayMs = std::max(30, static_cast<int>(t - lastDown) - m.steps.back().holdMs);
                    mapping::MacroStep st;
                    st.p = ldPoint(cx, pt);
                    st.holdMs = 40;
                    st.delayMs = 60;
                    m.steps.push_back(st);
                    lastDown = t;
                }
            }
            if (m.steps.empty()) {
                skipped[cls]++;
                continue;
            }
            m.point = m.steps.front().p;
            m.label = "Macro";
        } else {
            skipped[cls.isEmpty() ? QStringLiteral("không rõ loại") : cls]++;
            continue;
        }
        if (!m.key) {
            skipped[cls + QStringLiteral(" (phím không hỗ trợ)")]++;
            continue;
        }
        finish(s, m);
    }
    for (auto it = skipped.cbegin(); it != skipped.cend(); ++it)
        s.skipped << (it.value() > 1 ? QStringLiteral("%1 ×%2").arg(it.key()).arg(it.value()) : it.key());
    r.schemes.push_back(std::move(s));
    return r;
}

// ------------------------------------------------------------------ QtScrcpy
control::NormPoint qtPoint(const Ctx& cx, const QJsonValue& v) {
    const QJsonObject p = v.toObject();
    return cx.pt(num(p, "x", 0.5), num(p, "y", 0.5));
}

Result importQtScrcpy(const QJsonObject& root, const QString& baseName, double dst) {
    Result r;
    r.format = QStringLiteral("QtScrcpy");
    Ctx cx;
    cx.dst = dst;
    cx.src = dst;  // made on a phone: same shape, no remapping
    Scheme s;
    s.profile.name = baseName.toStdString();
    s.profile.appHint = QStringLiteral("Nhập từ QtScrcpy (%1)").arg(baseName).toStdString();
    s.profile.lockKey = keyFromQt(str(root, "switchKey"));
    QHash<QString, int> skipped;

    const QJsonObject mm = root.value(QLatin1String("mouseMoveMap")).toObject();
    if (!mm.isEmpty()) {
        // QtScrcpy divides mouse motion by speedRatio: bigger ratio = slower camera.
        constexpr double kRef = 3.0;
        const double rx = num(mm, "speedRatioX", num(mm, "speedRatio", kRef));
        const double ry = num(mm, "speedRatioY", num(mm, "speedRatio", kRef));
        Mapping look;
        look.type = MappingType::MouseLook;
        look.label = "Ngắm / camera";
        look.point = qtPoint(cx, mm.value(QLatin1String("startPos")));
        look.radius = 0.18f;
        look.sensitivity = static_cast<float>(std::clamp(kRef / std::max(rx, 0.05), 0.1, 10.0));
        look.sensitivityY = static_cast<float>(std::clamp(kRef / std::max(ry, 0.05), 0.1, 10.0));
        finish(s, look);
        Mapping turn = look;
        turn.label = "Xoay camera (giữ chuột phải)";
        turn.key = hid::kMouseRight;
        turn.hold = true;
        turn.mode = MappingMode::CursorOnly;
        finish(s, turn);
        const QJsonObject eyes = mm.value(QLatin1String("smallEyes")).toObject();
        if (!eyes.isEmpty() && keyFromQt(str(eyes, "key"))) {
            Mapping fl;
            fl.type = MappingType::FreeLook;
            fl.label = "Nhìn tự do";
            fl.key = keyFromQt(str(eyes, "key"));
            fl.point = qtPoint(cx, eyes.value(QLatin1String("pos")));
            fl.radius = 0.12f;
            finish(s, fl);
        }
    }

    for (const QJsonValue& v : root.value(QLatin1String("keyMapNodes")).toArray()) {
        const QJsonObject n = v.toObject();
        const QString type = str(n, "type");
        Mapping m;
        m.label = str(n, "comment").toStdString();
        if (type == QLatin1String("KMT_CLICK")) {
            m.key = keyFromQt(str(n, "key"));
            m.point = qtPoint(cx, n.value(QLatin1String("pos")));
            m.exitShooting = n.value(QLatin1String("switchMap")).toBool(false);
            if (s.profile.lockKey && (m.key == hid::kMouseLeft || m.key == hid::kMouseRight)) m.mode = MappingMode::ShootingOnly;
        } else if (type == QLatin1String("KMT_CLICK_TWICE")) {
            m.type = MappingType::Macro;
            m.key = keyFromQt(str(n, "key"));
            m.point = qtPoint(cx, n.value(QLatin1String("pos")));
            m.steps = {{m.point, 30, 60}, {m.point, 30, 0}};
        } else if (type == QLatin1String("KMT_CLICK_MULTI")) {
            m.type = MappingType::Macro;
            m.key = keyFromQt(str(n, "key"));
            for (const QJsonValue& cv : n.value(QLatin1String("clickNodes")).toArray()) {
                const QJsonObject cn = cv.toObject();
                if (!m.steps.empty()) m.steps.back().delayMs = std::max(30, static_cast<int>(num(cn, "delay", 60)));
                m.steps.push_back({qtPoint(cx, cn.value(QLatin1String("pos"))), 40, 60});
            }
            if (m.steps.empty()) {
                skipped[type]++;
                continue;
            }
            m.point = m.steps.front().p;
        } else if (type == QLatin1String("KMT_STEER_WHEEL")) {
            m.type = MappingType::Joystick;
            m.point = qtPoint(cx, n.value(QLatin1String("centerPos")));
            const double horiz = (num(n, "leftOffset", 0.1) + num(n, "rightOffset", 0.1)) / 2 * cx.src;
            const double vert = (num(n, "upOffset", 0.2) + num(n, "downOffset", 0.2)) / 2;
            m.radius = static_cast<float>(std::clamp((horiz + vert) / 2, 0.04, 0.35));
            m.up = keyFromQt(str(n, "upKey"));
            m.down = keyFromQt(str(n, "downKey"));
            m.left = keyFromQt(str(n, "leftKey"));
            m.right = keyFromQt(str(n, "rightKey"));
            if (m.label.empty()) m.label = "Di chuyển";
            finish(s, m);
            continue;
        } else if (type == QLatin1String("KMT_DRAG")) {
            m.type = MappingType::Swipe;
            m.key = keyFromQt(str(n, "key"));
            m.point = qtPoint(cx, n.value(QLatin1String("startPos")));
            m.point2 = qtPoint(cx, n.value(QLatin1String("endPos")));
        } else {
            skipped[type.isEmpty() ? QStringLiteral("không rõ loại") : type]++;
            continue;
        }
        if (!m.key) {
            skipped[type + QStringLiteral(" (phím không hỗ trợ)")]++;
            continue;
        }
        finish(s, m);
    }
    for (auto it = skipped.cbegin(); it != skipped.cend(); ++it)
        s.skipped << (it.value() > 1 ? QStringLiteral("%1 ×%2").arg(it.key()).arg(it.value()) : it.key());
    r.schemes.push_back(std::move(s));
    return r;
}
}  // namespace

float convertX(float x, double srcAspect, double dstAspect) {
    if (srcAspect <= 0 || dstAspect <= 0 || std::fabs(srcAspect - dstAspect) < 0.01) return x;
    const double k = srcAspect / dstAspect;
    const double left = x * k, right = 1.0 - (1.0 - x) * k, centre = 0.5 + (x - 0.5) * k;
    auto lerp = [](double a, double b, double t) { return a + (b - a) * t; };
    double out;
    if (x <= 0.30) out = left;
    else if (x < 0.40) out = lerp(left, centre, (x - 0.30) / 0.10);
    else if (x <= 0.60) out = centre;
    else if (x < 0.70) out = lerp(centre, right, (x - 0.60) / 0.10);
    else out = right;
    return clamp01(out);
}

hid::InputCode keyFromBlueStacks(const QString& raw) {
    const QString n = raw.trimmed();
    if (n.isEmpty() || n.contains('+') || n.startsWith(QLatin1String("Gamepad"))) return 0;  // combos, controller
    static const QHash<QString, QString> alias = {
        {"MouseLButton", "Mouse1"}, {"MouseRButton", "Mouse2"}, {"MouseMButton", "Mouse3"},
        {"MouseXButton1", "Mouse4"}, {"MouseXButton2", "Mouse5"}, {"MouseWheelUp", "WheelUp"},
        {"MouseWheelDown", "WheelDown"}, {"Shift", "LeftShift"}, {"LShift", "LeftShift"},
        {"RShift", "RightShift"}, {"Ctrl", "LeftCtrl"}, {"Control", "LeftCtrl"}, {"LeftControl", "LeftCtrl"},
        {"RightControl", "RightCtrl"}, {"Alt", "LeftAlt"}, {"Menu", "LeftAlt"}, {"Return", "Enter"},
        {"Esc", "Escape"}, {"Back", "Backspace"}, {"Capital", "CapsLock"}, {"Prior", "PageUp"},
        {"Next", "PageDown"}, {"Oem3", "Grave"}, {"OemTilde", "Grave"}, {"OemMinus", "Minus"},
        {"OemPlus", "Equal"}, {"OemComma", "Comma"}, {"OemPeriod", "Period"}, {"Oem2", "Slash"},
        {"OemQuestion", "Slash"}, {"Oem1", "Semicolon"}, {"OemSemicolon", "Semicolon"}, {"Oem7", "Quote"},
        {"OemQuotes", "Quote"}, {"Oem4", "LeftBracket"}, {"OemOpenBrackets", "LeftBracket"},
        {"Oem6", "RightBracket"}, {"OemCloseBrackets", "RightBracket"}, {"Oem5", "Backslash"},
        {"OemPipe", "Backslash"}, {"OemBackslash", "Backslash"},
    };
    QString name = alias.value(n, n);
    static const QRegularExpression wpfDigit(QStringLiteral("^D([0-9])$")), numPad(QStringLiteral("^NumPad([0-9])$"));
    if (const auto m = wpfDigit.match(name); m.hasMatch()) name = m.captured(1);
    if (const auto m = numPad.match(name); m.hasMatch()) name = QStringLiteral("Num") + m.captured(1);
    return hid::fromName(name.toStdString());
}

hid::InputCode keyFromWindowsVk(int vk) {
    switch (vk) {
        case 0: return 0;
        case 0x01: return hid::kMouseLeft;
        case 0x02: return hid::kMouseRight;
        case 0x04: return hid::kMouseMiddle;
        case 0x05: return hid::kMouseX1;
        case 0x06: return hid::kMouseX2;
        case 0x10: return hid::kLeftShift;
        case 0x11: return hid::kLeftCtrl;
        case 0x12: return hid::kLeftAlt;
        default: return hid::fromWindowsVk(static_cast<uint32_t>(vk), 0);
    }
}

hid::InputCode keyFromQt(const QString& raw) {
    QString n = raw.trimmed();
    if (n.isEmpty()) return 0;
    static const QHash<QString, QString> alias = {
        {"LeftButton", "Mouse1"}, {"RightButton", "Mouse2"}, {"MidButton", "Mouse3"}, {"MiddleButton", "Mouse3"},
        {"BackButton", "Mouse4"}, {"XButton1", "Mouse4"}, {"ForwardButton", "Mouse5"}, {"XButton2", "Mouse5"},
        {"Key_Shift", "LeftShift"}, {"Key_Control", "LeftCtrl"}, {"Key_Alt", "LeftAlt"},
        {"Key_Return", "Enter"}, {"Key_Enter", "Enter"}, {"Key_QuoteLeft", "Grave"}, {"Key_AsciiTilde", "Grave"},
        {"Key_BracketLeft", "LeftBracket"}, {"Key_BracketRight", "RightBracket"}, {"Key_Apostrophe", "Quote"},
        {"Key_PageUp", "PageUp"}, {"Key_PageDown", "PageDown"},
    };
    if (alias.contains(n)) return hid::fromName(alias.value(n).toStdString());
    if (n.startsWith(QLatin1String("Key_"))) n = n.mid(4);
    return hid::fromName(n.toStdString());
}

QString gameNameFromPackage(const QString& base) {
    static const QHash<QString, QString> known = {
        {"com.tencent.ig", "PUBG Mobile"},
        {"com.pubg.imobile", "BGMI"},
        {"com.vng.pubgmobile", "PUBG Mobile VN"},
        {"com.dts.freefireth", "Free Fire"},
        {"com.dts.freefiremax", "Free Fire MAX"},
        {"com.activision.callofduty.shooter", "Call of Duty Mobile"},
        {"com.vng.codmvn", "Call of Duty Mobile VN"},
        {"com.mojang.minecraftpe", "Minecraft"},
        {"com.roblox.client", "Roblox"},
        {"com.miHoYo.GenshinImpact", "Genshin Impact"},
        {"com.garena.game.kgvn", "Lien Quan Mobile"},
        {"com.mobile.legends", "Mobile Legends"},
        {"com.riotgames.league.wildrift", "Toc Chien - Wild Rift"},
        {"com.riotgames.league.wildriftvn", "Toc Chien - Wild Rift"},
        {"com.supercell.brawlstars", "Brawl Stars"},
        {"com.supercell.clashroyale", "Clash Royale"},
        {"com.kiloo.subwaysurf", "Subway Surfers"},
        {"com.innersloth.spacemafia", "Among Us"},
        {"com.ea.gp.fifamobile", "FC Mobile"},
    };
    const QString key = base.trimmed();
    if (known.contains(key)) return known.value(key);
    return key.isEmpty() ? QStringLiteral("Profile nhập") : key;
}

Result importData(const QByteArray& data, const QString& fileName, double targetAspect) {
    QJsonParseError pe{};
    // BlueStacks writes a UTF-8 BOM; QJsonDocument does not skip it.
    QByteArray bytes = data;
    if (bytes.startsWith("\xEF\xBB\xBF")) bytes.remove(0, 3);
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &pe);
    Result r;
    if (!doc.isObject()) {
        r.error = QStringLiteral("Không đọc được tệp: %1").arg(pe.errorString());
        return r;
    }
    const QJsonObject root = doc.object();
    const QString base = QFileInfo(fileName).completeBaseName();
    const double dst = targetAspect > 0.5 ? targetAspect : 19.5 / 9.0;
    if (root.contains(QLatin1String("ControlSchemes"))) return importBlueStacks(root, base, dst);
    if (root.contains(QLatin1String("keyboardMappings"))) return importLdPlayer(root, base, dst);
    if (root.contains(QLatin1String("keyMapNodes"))) return importQtScrcpy(root, base, dst);
    r.error = QStringLiteral("Không nhận ra định dạng. Hỗ trợ: BlueStacks (.cfg), LDPlayer (.kmp), QtScrcpy (.json).");
    return r;
}

Result importFile(const QString& path, double targetAspect) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        Result r;
        r.error = QStringLiteral("Không mở được %1").arg(path);
        return r;
    }
    return importData(f.readAll(), path, targetAspect);
}

}  // namespace pcm::importer
