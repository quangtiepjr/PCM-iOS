#include "KeyMapStore.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QObject>
#include <QRegularExpression>

#include <algorithm>

#include "AppSettings.h"
#include "core/HidUsage.h"

namespace pcm {

using mapping::Mapping;
using mapping::MappingType;
using mapping::Profile;

namespace {
QString keyName(hid::InputCode c) { return c ? QString::fromStdString(hid::name(c)) : QString(); }
hid::InputCode keyCode(const QJsonValue& v) { return v.isString() ? hid::fromName(v.toString().toStdString()) : 0; }
}  // namespace

KeyMapStore::KeyMapStore() : dir_(AppSettings::dataDir() + "/keymaps") { QDir().mkpath(dir_); }

QString KeyMapStore::pathFor(const QString& name) const {
    QString safe = name;
    safe.replace(QRegularExpression(R"([\\/:*?"<>|])"), "_");
    return dir_ + "/" + safe + ".json";
}

QStringList KeyMapStore::names() const {
    QStringList out;
    // The file name is the profile's identity; save() always writes <name>.json.
    for (const auto& f : QDir(dir_).entryInfoList({"*.json"}, QDir::Files, QDir::Name)) out << f.completeBaseName();
    return out;
}

QJsonObject KeyMapStore::toJson(const Profile& p) {
    QJsonArray arr;
    for (const Mapping& m : p.mappings) {
        QJsonObject o{{"type", mapping::toString(m.type)}, {"label", QString::fromStdString(m.label)},
                      {"x", m.point.x}, {"y", m.point.y}};
        switch (m.type) {
            case MappingType::Tap: o["key"] = keyName(m.key); break;
            case MappingType::RepeatTap:
                o["key"] = keyName(m.key);
                o["intervalMs"] = m.intervalMs;
                break;
            case MappingType::Swipe:
                o["key"] = keyName(m.key);
                o["x2"] = m.point2.x;
                o["y2"] = m.point2.y;
                o["durationMs"] = m.durationMs;
                break;
            case MappingType::Joystick:
                o["up"] = keyName(m.up);
                o["down"] = keyName(m.down);
                o["left"] = keyName(m.left);
                o["right"] = keyName(m.right);
                o["radius"] = m.radius;
                break;
            case MappingType::MouseLook:
                if (m.key) o[m.hold ? "holdKey" : "toggleKey"] = keyName(m.key);
                o["radius"] = m.radius;
                o["sensitivity"] = m.sensitivity;
                o["sensitivityY"] = m.sensitivityY;
                if (m.invertY) o["invertY"] = true;
                break;
            case MappingType::FreeLook:
                o["key"] = keyName(m.key);
                o["radius"] = m.radius;
                o["sensitivity"] = m.sensitivity;
                o["sensitivityY"] = m.sensitivityY;
                if (m.invertY) o["invertY"] = true;
                break;
            case MappingType::SkillCast:
            case MappingType::MoveToCursor:
                o["key"] = keyName(m.key);
                o["radius"] = m.radius;
                o["ox"] = m.origin.x;
                o["oy"] = m.origin.y;
                break;
            case MappingType::Zoom:
                o["key"] = keyName(m.key);
                o["key2"] = keyName(m.key2);
                o["radius"] = m.radius;
                break;
            case MappingType::Macro: {
                o["key"] = keyName(m.key);
                QJsonArray steps;
                for (const auto& st : m.steps)
                    steps.append(QJsonObject{{"x", st.p.x}, {"y", st.p.y}, {"holdMs", st.holdMs}, {"delayMs", st.delayMs}});
                o["steps"] = steps;
                break;
            }
        }
        if (m.mode != mapping::MappingMode::Always) o["mode"] = mapping::toString(m.mode);
        if (m.exitShooting) o["exitShooting"] = true;
        arr.append(o);
    }
    QJsonObject root{{"format", "pcm-keymap/1"},
                     {"name", QString::fromStdString(p.name)},
                     {"app", QString::fromStdString(p.appHint)},
                     {"landscape", p.landscape},
                     {"mappings", arr}};
    if (p.lockKey) root["lockKey"] = keyName(p.lockKey);
    return root;
}

std::optional<Profile> KeyMapStore::fromJson(const QJsonObject& o, QString* error) {
    Profile p;
    p.name = o.value("name").toString().toStdString();
    if (p.name.empty()) {
        if (error) *error = QObject::tr("Profile thiếu trường \"name\"");
        return std::nullopt;
    }
    p.appHint = o.value("app").toString().toStdString();
    p.landscape = o.value("landscape").toBool(true);
    p.lockKey = keyCode(o.value("lockKey"));
    for (const QJsonValue& v : o.value("mappings").toArray()) {
        const QJsonObject m = v.toObject();
        Mapping x;
        x.type = mapping::mappingTypeFromString(m.value("type").toString().toStdString());
        x.label = m.value("label").toString().toStdString();
        x.point = {static_cast<float>(m.value("x").toDouble(0.5)), static_cast<float>(m.value("y").toDouble(0.5))};
        x.point2 = {static_cast<float>(m.value("x2").toDouble(x.point.x)),
                    static_cast<float>(m.value("y2").toDouble(x.point.y))};
        x.key = keyCode(m.contains("key") ? m.value("key") : m.value("toggleKey"));
        x.up = keyCode(m.value("up"));
        x.down = keyCode(m.value("down"));
        x.left = keyCode(m.value("left"));
        x.right = keyCode(m.value("right"));
        x.radius = static_cast<float>(m.value("radius").toDouble(0.10));
        x.sensitivity = static_cast<float>(m.value("sensitivity").toDouble(1.0));
        x.sensitivityY = static_cast<float>(m.value("sensitivityY").toDouble(x.sensitivity));
        x.invertY = m.value("invertY").toBool(false);
        x.mode = mapping::mappingModeFromString(m.value("mode").toString().toStdString());
        x.exitShooting = m.value("exitShooting").toBool(false);
        if (m.contains("holdKey")) {
            x.key = keyCode(m.value("holdKey"));
            x.hold = true;
        }
        x.durationMs = m.value("durationMs").toInt(120);
        x.intervalMs = m.value("intervalMs").toInt(80);
        x.key2 = keyCode(m.value("key2"));
        x.origin = {static_cast<float>(m.value("ox").toDouble(0.5)), static_cast<float>(m.value("oy").toDouble(0.5))};
        for (const QJsonValue& sv : m.value("steps").toArray()) {
            const QJsonObject so = sv.toObject();
            mapping::MacroStep st;
            st.p = {static_cast<float>(std::clamp(so.value("x").toDouble(0.5), 0.0, 1.0)),
                    static_cast<float>(std::clamp(so.value("y").toDouble(0.5), 0.0, 1.0))};
            st.holdMs = std::clamp(so.value("holdMs").toInt(40), 16, 5000);
            st.delayMs = std::clamp(so.value("delayMs").toInt(80), 0, 10000);
            x.steps.push_back(st);
        }
        if (x.type == MappingType::Macro && !x.steps.empty() && !m.contains("x")) x.point = x.steps.front().p;
        const bool valid = x.point.x >= 0 && x.point.x <= 1 && x.point.y >= 0 && x.point.y <= 1;
        if (!valid) {
            if (error) *error = QObject::tr("Tọa độ ngoài khoảng 0..1 trong \"%1\"").arg(QString::fromStdString(x.label));
            return std::nullopt;
        }
        p.mappings.push_back(x);
    }
    return p;
}

std::optional<Profile> KeyMapStore::load(const QString& name) const {
    QFile f(pathFor(name));
    if (!f.open(QIODevice::ReadOnly)) return std::nullopt;
    auto p = fromJson(QJsonDocument::fromJson(f.readAll()).object());
    if (p) p->name = name.toStdString();  // keep file name and profile name in sync
    return p;
}

bool KeyMapStore::save(const Profile& p, QString* error) const {
    QFile f(pathFor(QString::fromStdString(p.name)));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = f.errorString();
        return false;
    }
    f.write(QJsonDocument(toJson(p)).toJson(QJsonDocument::Indented));
    return true;
}

bool KeyMapStore::remove(const QString& name) const { return QFile::remove(pathFor(name)); }

std::optional<Profile> KeyMapStore::importFile(const QString& path, QString* error) const {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return std::nullopt;
    }
    QJsonParseError pe{};
    const auto doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError) {
        if (error) *error = pe.errorString();
        return std::nullopt;
    }
    auto p = fromJson(doc.object(), error);
    if (p) save(*p, error);
    return p;
}

bool KeyMapStore::exportFile(const Profile& p, const QString& path) const {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(QJsonDocument(toJson(p)).toJson(QJsonDocument::Indented));
    return true;
}

void KeyMapStore::installSamples(const QString& samplesDir, bool overwrite) const {
    for (const auto& fi : QDir(samplesDir).entryInfoList({"*.json"}, QDir::Files)) {
        const QString target = dir_ + "/" + fi.fileName();
        if (QFile::exists(target)) {
            if (!overwrite) continue;
            QFile::remove(target);
        }
        QFile::copy(fi.absoluteFilePath(), target);
        QFile(target).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ReadUser | QFile::WriteUser);
    }
}

}  // namespace pcm
