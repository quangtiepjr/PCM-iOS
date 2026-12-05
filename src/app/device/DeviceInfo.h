#pragma once

#include <QDateTime>
#include <QMetaType>
#include <QString>

namespace pcm {

enum class PairState {
    Unknown,
    NotPaired,
    WaitingForTrust,  // "Trust This Computer?" is on screen
    Locked,           // unlock the iPhone, then the prompt appears
    Denied,           // user tapped "Don't Trust"
    Paired,
    Error,
};

QString pairStateText(PairState s);

// Only identifiers Apple exposes through lockdownd to a paired host, and only
// what the UI needs. Serial number, IMEI, phone number etc. are deliberately
// never queried (docs/SECURITY.md).
struct DeviceInfo {
    QString udid;
    QString name;            // DeviceName ("iPhone của Lan")
    QString productType;     // "iPhone17,1"
    QString marketingName;   // "iPhone 16 Pro"
    QString iosVersion;      // ProductVersion
    QString buildVersion;
    QString deviceClass;     // "iPhone"
    QString hardwareModel;   // "D93AP"
    QString connector;       // "Lightning" / "USB-C"
    int screenWidth = 0;     // pixels (lockdown com.apple.mobile.iTunes)
    int screenHeight = 0;
    double screenScale = 0;
    int batteryPercent = -1; // -1 = unknown
    bool charging = false;
    bool externalPower = false;
    bool viaUsb = true;
    PairState pair = PairState::Unknown;
    QString lastError;
    QDateTime connectedAt;
    bool infoLoaded = false;

    int iosMajor() const;
    bool meetsMinimumIos() const { return iosMajor() >= 18; }
    QString title() const;
};

}  // namespace pcm

Q_DECLARE_METATYPE(pcm::DeviceInfo)
