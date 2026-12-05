#include "Theme.h"

#include <QApplication>
#include <QFont>
#include <QFontDatabase>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QStyleHints>

namespace pcm::ui {
namespace {

bool g_dark = false;

QString iconFontFamily() {
    static const QString f = QFontDatabase::families().contains("Segoe Fluent Icons") ? "Segoe Fluent Icons"
                                                                                       : "Segoe MDL2 Assets";
    return f;
}

const char* kStyle = R"(
* { font-family: "Segoe UI Variable Text", "Segoe UI"; font-size: 10pt; }
QMainWindow, QWidget#page { background: %BG%; }
QWidget#sidebar { background: %SIDEBAR%; border-right: 1px solid %BORDER%; }
QListWidget#nav { background: transparent; border: none; outline: 0; }
QListWidget#nav::item { padding: 9px 12px; margin: 2px 8px; border-radius: 6px; color: %TEXT%; }
QListWidget#nav::item:hover { background: %HOVER%; }
QListWidget#nav::item:selected { background: %SELECTED%; color: %TEXT%; }
QLabel#appTitle { font-size: 14pt; font-weight: 600; color: %TEXT%; padding: 14px 18px 6px 18px; }
QLabel#appSubtitle { color: %MUTED%; padding: 0 18px 12px 18px; }
QLabel#pageTitle { font-size: 18pt; font-weight: 600; color: %TEXT%; }
QLabel#muted, QLabel[muted="true"] { color: %MUTED%; }
QLabel#metricValue { font-size: 16pt; font-weight: 600; color: %TEXT%; }
QFrame#card { background: %CARD%; border: 1px solid %BORDER%; border-radius: 10px; }
QLabel#cardTitle { font-weight: 600; color: %TEXT%; }
QPushButton { background: %CARD%; border: 1px solid %BORDER%; border-radius: 6px; padding: 6px 14px; color: %TEXT%; }
QPushButton:hover { background: %HOVER%; }
QPushButton:pressed { background: %SELECTED%; }
QPushButton:checked { background: %ACCENT%; color: white; border-color: %ACCENT%; }
QPushButton#primary { background: %ACCENT%; color: white; border-color: %ACCENT%; }
QPushButton#primary:hover { background: %ACCENT_HOVER%; }
QPushButton:disabled { color: %MUTED%; }
QToolBar { background: %BG%; border: none; border-bottom: 1px solid %BORDER%; spacing: 4px; padding: 4px 8px; }
QToolButton { border-radius: 6px; padding: 5px 8px; color: %TEXT%; }
QToolButton:hover { background: %HOVER%; }
QToolButton:checked { background: %SELECTED%; }
QStatusBar { background: %SIDEBAR%; color: %MUTED%; border-top: 1px solid %BORDER%; }
QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox, QPlainTextEdit, QTableWidget {
    background: %INPUT%; border: 1px solid %BORDER%; border-radius: 6px; padding: 4px 6px; color: %TEXT%;
    selection-background-color: %ACCENT%;
}
QHeaderView::section { background: %CARD%; color: %MUTED%; border: none; border-bottom: 1px solid %BORDER%; padding: 6px; }
QTableWidget { gridline-color: %BORDER%; }
QGroupBox { border: 1px solid %BORDER%; border-radius: 10px; margin-top: 14px; padding: 12px; background: %CARD%; color: %TEXT%; }
QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 4px; color: %TEXT%; font-weight: 600; }
QCheckBox, QRadioButton { color: %TEXT%; }
QScrollArea { border: none; background: transparent; }
QSlider::groove:horizontal { height: 4px; background: %BORDER%; border-radius: 2px; }
QSlider::handle:horizontal { background: %ACCENT%; width: 16px; margin: -6px 0; border-radius: 8px; }
)";

}  // namespace

bool isDark() { return g_dark; }
QColor accent() { return QColor("#2F6FEB"); }

void applyTheme(const QString& name) {
    bool dark = name == "dark";
    if (name == "system") dark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
    g_dark = dark;
    QString css = QString::fromUtf8(kStyle);
    const auto set = [&](const char* key, const char* light, const char* darkv) {
        css.replace(key, dark ? darkv : light);
    };
    set("%BG%", "#F7F8FA", "#17181B");
    set("%SIDEBAR%", "#EFF1F5", "#1E1F23");
    set("%CARD%", "#FFFFFF", "#24262B");
    set("%INPUT%", "#FFFFFF", "#1B1C20");
    set("%BORDER%", "#DDE1E8", "#34363D");
    set("%HOVER%", "#E4E8F0", "#2D3037");
    set("%SELECTED%", "#D6E2FB", "#2B3A57");
    set("%TEXT%", "#1A1C21", "#ECEDEF");
    set("%MUTED%", "#646B78", "#9A9FA8");
    set("%ACCENT_HOVER%", "#255BC7", "#3F7CF0");
    css.replace("%ACCENT%", accent().name());

    QPalette pal;
    pal.setColor(QPalette::Window, dark ? QColor("#17181B") : QColor("#F7F8FA"));
    pal.setColor(QPalette::WindowText, dark ? QColor("#ECEDEF") : QColor("#1A1C21"));
    pal.setColor(QPalette::Base, dark ? QColor("#1B1C20") : QColor("#FFFFFF"));
    pal.setColor(QPalette::Text, dark ? QColor("#ECEDEF") : QColor("#1A1C21"));
    pal.setColor(QPalette::Button, dark ? QColor("#24262B") : QColor("#FFFFFF"));
    pal.setColor(QPalette::ButtonText, dark ? QColor("#ECEDEF") : QColor("#1A1C21"));
    pal.setColor(QPalette::Highlight, accent());
    pal.setColor(QPalette::HighlightedText, Qt::white);
    pal.setColor(QPalette::ToolTipBase, dark ? QColor("#24262B") : QColor("#FFFFFF"));
    pal.setColor(QPalette::ToolTipText, dark ? QColor("#ECEDEF") : QColor("#1A1C21"));
    qApp->setPalette(pal);
    qApp->setStyleSheet(css);
}

QIcon glyphIcon(Glyph g, const QColor& color) {
    const QColor c = color.isValid() ? color : (g_dark ? QColor("#ECEDEF") : QColor("#1A1C21"));
    QIcon icon;
    for (int size : {16, 20, 24, 32}) {
        QPixmap pm(size * 2, size * 2);
        pm.setDevicePixelRatio(2.0);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::TextAntialiasing);
        QFont f(iconFontFamily());
        f.setPixelSize(size - 2);
        p.setFont(f);
        p.setPen(c);
        p.drawText(QRect(0, 0, size, size), Qt::AlignCenter, QString(QChar(static_cast<ushort>(g))));
        p.end();
        icon.addPixmap(pm);
    }
    return icon;
}

}  // namespace pcm::ui
