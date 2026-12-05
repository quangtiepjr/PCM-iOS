// Persistent settings (INI file in %APPDATA%\easyMirror). Contains no device
// secrets: pair records live in Apple's own store (docs/SECURITY.md).
#pragma once

#include <QString>

namespace pcm {

struct AppSettings {
    // Streaming
    QString codec = "h264";        // "h264" | "hevc"
    int fps = 60;
    int bitrateMbps = 12;
    int maxLongSide = 0;           // 0 = native resolution
    int keyframeIntervalMs = 2000;
    bool lowLatency = true;
    bool hwDecode = true;
    bool autoQuality = true;
    bool autoStartMirroring = true;
    bool gamingMode = false;
    int devicePort = 41720;
    QString debugTcpEndpoint;      // "127.0.0.1:41720" -> use tools/fake_device.py instead of usbmux

    // UI
    QString theme = "system";      // "system" | "light" | "dark" | "glass" | "glass-dark" (Liquid Glass)
    bool minimizeToTray = false;
    bool notifications = true;
    bool verboseLog = false;
    bool showOverlayStats = true;

    // Control
    QString backend = "hid-bridge";  // "none" | "hid-bridge" | "win-ble" | "wda"
    QString comPort;
    int bridgeMode = 0;             // bridge::Mode
    double countsPerPoint = 1.0;
    int maxStep = 24;
    int rehomeEvery = 0;
    bool ctrlAsCommand = true;
    int rightClick = 0;             // InputRouter::RightClick
    bool hoverFollow = true;   // iPhone pointer follows the PC mouse (motion is coalesced)
    double lookSensitivity = 1.0;   // global camera gain, X
    double lookSensitivityY = 1.0;  // global camera gain, Y
    int wdaPort = 8100;
    QString activeProfile;
    bool mappingEnabled = false;
    bool overlayKeys = true;        // key hints over the video while Key Mapping is on
    int overlayOpacity = 70;        // %

    static AppSettings load();
    void save() const;
    static QString dataDir();     // %APPDATA%\easyMirror
    static void migrateFromOldName();  // copies %APPDATA%\PCM-iOS once (app renamed in 0.11)
    static QString logDir();      // %LOCALAPPDATA%\easyMirror\logs
};

}  // namespace pcm
