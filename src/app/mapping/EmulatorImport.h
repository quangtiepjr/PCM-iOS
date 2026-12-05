// Imports key-mapping files made for Android emulators and turns them into
// easyMirror profiles, so a config from BlueStacks, LDPlayer or QtScrcpy can be
// loaded and played straight away.
//
//   BlueStacks 5  .cfg  JSON: ControlSchemes[] -> GameControls[] ("$type": "Tap, Bluestacks", ...),
//                       X/Y in percent of a 16:9 screen, key names like "MouseRButton", "Oem3".
//   LDPlayer      .kmp  JSON: keyboardMappings[] ({"class": "ClassKeyboardPoint", "data": ...}),
//                       coordinates 0..10000, Windows virtual-key codes, screen size in configInfo.
//   QtScrcpy      .json JSON: keyMapNodes[] (KMT_CLICK, KMT_STEER_WHEEL, ...), switchKey, mouseMoveMap,
//                       coordinates 0..1, Qt key names ("Key_W", "LeftButton").
//
// Emulators run 16:9 screens while iPhones are wider (19.5:9). Game HUDs keep
// their buttons a fixed distance from the nearest screen edge, so x positions
// are remapped edge-relative (see convertX); y is unchanged.
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include "core/KeyMap.h"

namespace pcm::importer {

struct Scheme {
    mapping::Profile profile;
    int converted = 0;     // controls turned into mappings
    QStringList skipped;   // what could not be converted, for the summary shown to the user
};

struct Result {
    QString format;        // "BlueStacks", "LDPlayer", "QtScrcpy"; empty on error
    QList<Scheme> schemes; // BlueStacks files can hold several control schemes
    int selected = 0;      // the scheme the emulator had selected
    QString error;
};

// targetAspect = width / height of the iPhone picture (landscape iPhone ~ 2.17).
Result importFile(const QString& path, double targetAspect);
Result importData(const QByteArray& data, const QString& fileName, double targetAspect);

// Building blocks, exposed for tests.
float convertX(float x, double srcAspect, double dstAspect);
hid::InputCode keyFromBlueStacks(const QString& name);
hid::InputCode keyFromWindowsVk(int vk);
hid::InputCode keyFromQt(const QString& name);
QString gameNameFromPackage(const QString& fileBaseName);

}  // namespace pcm::importer
