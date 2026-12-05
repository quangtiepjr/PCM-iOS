#pragma once

#include <QColor>
#include <QIcon>
#include <QString>

namespace pcm::ui {

enum class Glyph : ushort {
    Home = 0xE80F,
    Phone = 0xE8EA,
    Screen = 0xE7F4,
    Keyboard = 0xE765,
    Game = 0xE7FC,
    Speed = 0xEC4A,
    Settings = 0xE713,
    Play = 0xE768,
    Stop = 0xE71A,
    FullScreen = 0xE740,
    Rotate = 0xE7AD,
    Camera = 0xE722,
    Mouse = 0xE962,
    Text = 0xE8D2,
    Lock = 0xE72E,
    Back = 0xE72B,
    Apps = 0xE71D,
    Info = 0xE946,
    Tag = 0xE8EC,
};

// "system" | "light" | "dark" | "glass" | "glass-dark"
void applyTheme(const QString& name);
bool isDark();
// Liquid Glass: translucent sidebar, cards and pill buttons over a soft colour
// backdrop (ui::Backdrop). Popups and dialogs stay opaque.
bool isGlass();
QColor accent();
QColor textColor();
// Icon drawn from Segoe Fluent Icons (Windows 11) / Segoe MDL2 Assets (Windows 10).
QIcon glyphIcon(Glyph g, const QColor& color = QColor());
// Checkable tool buttons: normal glyph when off, white glyph (on the accent fill) when on.
QIcon glyphToggleIcon(Glyph g);

}  // namespace pcm::ui
