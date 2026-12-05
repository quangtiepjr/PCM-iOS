#include "AppSettings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

namespace pcm {

namespace {
QString settingsPath() { return AppSettings::dataDir() + "/settings.ini"; }
}  // namespace

namespace {
// Copies a folder tree without overwriting anything that already exists.
void copyTree(const QString& from, const QString& to) {
    QDir src(from);
    QDir().mkpath(to);
    for (const QFileInfo& fi : src.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString target = to + "/" + fi.fileName();
        if (fi.isDir()) copyTree(fi.absoluteFilePath(), target);
        else if (!QFile::exists(target)) QFile::copy(fi.absoluteFilePath(), target);
    }
}
}  // namespace

void AppSettings::migrateFromOldName() {
    // The app was called PCM-iOS before 0.11: keep the user's settings and
    // key-mapping profiles when the data folder name changes.
    const QString d = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString old = QDir(d).absoluteFilePath(QStringLiteral("../PCM-iOS"));
    if (!QDir(old).exists() || QFile::exists(d + "/settings.ini")) return;
    copyTree(old, d);
}

QString AppSettings::dataDir() {
    const QString d = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(d);
    return d;
}

QString AppSettings::logDir() {
    const QString d = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/logs";
    QDir().mkpath(d);
    return d;
}

AppSettings AppSettings::load() {
    AppSettings s;
    QSettings q(settingsPath(), QSettings::IniFormat);
    q.beginGroup("stream");
    s.codec = q.value("codec", s.codec).toString();
    s.fps = q.value("fps", s.fps).toInt();
    s.bitrateMbps = q.value("bitrateMbps", s.bitrateMbps).toInt();
    s.maxLongSide = q.value("maxLongSide", s.maxLongSide).toInt();
    s.keyframeIntervalMs = q.value("keyframeIntervalMs", s.keyframeIntervalMs).toInt();
    s.lowLatency = q.value("lowLatency", s.lowLatency).toBool();
    s.hwDecode = q.value("hwDecode", s.hwDecode).toBool();
    s.autoQuality = q.value("autoQuality", s.autoQuality).toBool();
    s.autoStartMirroring = q.value("autoStart", s.autoStartMirroring).toBool();
    s.gamingMode = q.value("gamingMode", s.gamingMode).toBool();
    s.devicePort = q.value("devicePort", s.devicePort).toInt();
    s.debugTcpEndpoint = q.value("debugTcp", s.debugTcpEndpoint).toString();
    q.endGroup();

    q.beginGroup("ui");
    s.theme = q.value("theme", s.theme).toString();
    s.minimizeToTray = q.value("minimizeToTray", s.minimizeToTray).toBool();
    s.notifications = q.value("notifications", s.notifications).toBool();
    s.verboseLog = q.value("verboseLog", s.verboseLog).toBool();
    s.showOverlayStats = q.value("overlayStats", s.showOverlayStats).toBool();
    q.endGroup();

    q.beginGroup("control");
    s.backend = q.value("backend", s.backend).toString();
    s.comPort = q.value("comPort", s.comPort).toString();
    s.bridgeMode = q.value("bridgeMode", s.bridgeMode).toInt();
    s.countsPerPoint = q.value("countsPerPoint", s.countsPerPoint).toDouble();
    s.maxStep = q.value("maxStep", s.maxStep).toInt();
    s.rehomeEvery = q.value("rehomeEvery", s.rehomeEvery).toInt();
    s.ctrlAsCommand = q.value("ctrlAsCommand", s.ctrlAsCommand).toBool();
    s.rightClick = q.value("rightClick", s.rightClick).toInt();
    s.hoverFollow = q.value("hoverFollow", s.hoverFollow).toBool();
    s.lookSensitivity = q.value("lookSensitivity", s.lookSensitivity).toDouble();
    s.lookSensitivityY = q.value("lookSensitivityY", s.lookSensitivity).toDouble();
    s.wdaPort = q.value("wdaPort", s.wdaPort).toInt();
    s.activeProfile = q.value("activeProfile", s.activeProfile).toString();
    s.mappingEnabled = q.value("mappingEnabled", s.mappingEnabled).toBool();
    s.overlayKeys = q.value("overlayKeys", s.overlayKeys).toBool();
    s.overlayOpacity = std::clamp(q.value("overlayOpacity", s.overlayOpacity).toInt(), 10, 100);
    q.endGroup();

    // Sanitise values edited by hand.
    s.fps = std::clamp(s.fps, 15, 120);
    s.bitrateMbps = std::clamp(s.bitrateMbps, 1, 80);
    s.countsPerPoint = std::clamp(s.countsPerPoint, 0.1, 20.0);
    s.maxStep = std::clamp(s.maxStep, 1, 127);
    return s;
}

void AppSettings::save() const {
    QSettings q(settingsPath(), QSettings::IniFormat);
    q.beginGroup("stream");
    q.setValue("codec", codec);
    q.setValue("fps", fps);
    q.setValue("bitrateMbps", bitrateMbps);
    q.setValue("maxLongSide", maxLongSide);
    q.setValue("keyframeIntervalMs", keyframeIntervalMs);
    q.setValue("lowLatency", lowLatency);
    q.setValue("hwDecode", hwDecode);
    q.setValue("autoQuality", autoQuality);
    q.setValue("autoStart", autoStartMirroring);
    q.setValue("gamingMode", gamingMode);
    q.setValue("devicePort", devicePort);
    q.setValue("debugTcp", debugTcpEndpoint);
    q.endGroup();

    q.beginGroup("ui");
    q.setValue("theme", theme);
    q.setValue("minimizeToTray", minimizeToTray);
    q.setValue("notifications", notifications);
    q.setValue("verboseLog", verboseLog);
    q.setValue("overlayStats", showOverlayStats);
    q.endGroup();

    q.beginGroup("control");
    q.setValue("backend", backend);
    q.setValue("comPort", comPort);
    q.setValue("bridgeMode", bridgeMode);
    q.setValue("countsPerPoint", countsPerPoint);
    q.setValue("maxStep", maxStep);
    q.setValue("rehomeEvery", rehomeEvery);
    q.setValue("ctrlAsCommand", ctrlAsCommand);
    q.setValue("rightClick", rightClick);
    q.setValue("hoverFollow", hoverFollow);
    q.setValue("lookSensitivity", lookSensitivity);
    q.setValue("lookSensitivityY", lookSensitivityY);
    q.setValue("wdaPort", wdaPort);
    q.setValue("activeProfile", activeProfile);
    q.setValue("mappingEnabled", mappingEnabled);
    q.setValue("overlayKeys", overlayKeys);
    q.setValue("overlayOpacity", overlayOpacity);
    q.endGroup();
}

}  // namespace pcm
