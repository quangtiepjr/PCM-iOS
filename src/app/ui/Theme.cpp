#include "Theme.h"

#include <QApplication>
#include <QFont>
#include <QFontDatabase>
#include <QHash>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QStyleHints>

namespace pcm::ui {
namespace {

bool g_dark = false;
bool g_glass = false;

QString iconFontFamily() {
    static const QString f = QFontDatabase::families().contains("Segoe Fluent Icons") ? "Segoe Fluent Icons"
                                                                                       : "Segoe MDL2 Assets";
    return f;
}

const char* kStyle = R"(
* { font-family: "Segoe UI Variable Text", "Segoe UI"; font-size: 10pt; }
QMainWindow { background: %WINDOW%; }
QWidget#page { background: %BG%; }
QWidget#sidebar { background: %SIDEBAR%; border-right: 1px solid %BORDER%; }
QWidget#mirrorBar { background: %BAR%; border-bottom: 1px solid %BORDER%; }
QFrame#barSep { background: %BORDER%; border: none; }
QFrame#sidebarSep { background: %BORDER%; border: none; min-height: 1px; max-height: 1px; margin: 4px 16px; }
QScrollArea > QWidget#qt_scrollarea_viewport { background: transparent; }
QListWidget { background: %INPUT%; border: 1px solid %BORDER%; border-radius: %RADIUS_S%; color: %TEXT%; outline: 0; }
QListWidget::item { padding: 4px 6px; border-radius: 4px; }
QListWidget::item:selected { background: %SELECTED%; color: %TEXT%; }
QListWidget#nav { background: transparent; border: none; outline: 0; }
QListWidget#nav::item { padding: 9px 12px; margin: 2px 8px; border-radius: %RADIUS_S%; color: %TEXT%; }
QListWidget#nav::item:hover { background: %HOVER%; }
QListWidget#nav::item:selected { background: %SELECTED%; color: %TEXT%; }
QLabel#appTitle { font-size: 14pt; font-weight: 600; color: %TEXT%; }
QLabel#appSubtitle { color: %MUTED%; }
QLabel#version { color: %MUTED%; font-size: 8pt; padding: 2px 20px 0 20px; }
QLabel#pageTitle { font-size: 18pt; font-weight: 600; color: %TEXT%; }
QLabel#muted, QLabel[muted="true"] { color: %MUTED%; }
QLabel#savedTag { color: %OK%; font-weight: 600; }
QLabel#metricValue { font-size: 16pt; font-weight: 600; color: %TEXT%; }
QLabel#keycap {
    background: %INPUT%; border: 1px solid %BORDER%; border-bottom-width: 2px; border-radius: 5px;
    padding: 1px 7px; color: %TEXT%; font-family: "Segoe UI Semibold", "Segoe UI"; font-size: 9pt;
}
QFrame#card { background: %CARD%; border: 1px solid %BORDER%; border-radius: %RADIUS_L%; }
QLabel#cardTitle { font-weight: 600; color: %TEXT%; }
QPushButton { background: %CARD%; border: 1px solid %BORDER%; border-radius: %RADIUS_B%; padding: 6px 14px; color: %TEXT%; }
QPushButton:hover { background: %HOVER%; }
QPushButton:pressed { background: %SELECTED%; }
QPushButton:checked { background: %ACCENT%; color: white; border-color: %ACCENT%; }
QPushButton#primary { background: %ACCENT%; color: white; border-color: %ACCENT%; }
QPushButton#primary:hover { background: %ACCENT_HOVER%; }
QPushButton:disabled { color: %MUTED%; }
QToolBar { background: %BG%; border: none; border-bottom: 1px solid %BORDER%; spacing: 4px; padding: 4px 8px; }
QToolButton { border: 1px solid transparent; border-radius: %RADIUS_B%; padding: 5px; color: %TEXT%; }
QToolButton:hover { background: %HOVER%; border-color: %BORDER%; }
QToolButton:pressed { background: %SELECTED%; }
QToolButton:checked { background: %ACCENT%; border-color: %ACCENT%; }
QToolButton:checked:hover { background: %ACCENT_HOVER%; }
QToolButton#primary { background: %ACCENT%; border-color: %ACCENT%; padding: 5px 9px; }
QToolButton#primary:hover { background: %ACCENT_HOVER%; }
QToolButton#primary[stop="true"] { background: #D64545; border-color: #D64545; }
QStatusBar { background: %SIDEBAR%; color: %MUTED%; border-top: 1px solid %BORDER%; }
QStatusBar QLabel { color: %MUTED%; }
QLineEdit, QComboBox, QSpinBox, QDoubleSpinBox, QPlainTextEdit, QTableWidget {
    background: %INPUT%; border: 1px solid %BORDER%; border-radius: %RADIUS_S%; padding: 4px 6px; color: %TEXT%;
    selection-background-color: %ACCENT%;
}
QComboBox QAbstractItemView {
    background: %POPUP%; color: %TEXT%; border: 1px solid %POPUP_BORDER%; selection-background-color: %ACCENT%;
    selection-color: white; outline: 0;
}
QMenu { background: %POPUP%; color: %TEXT%; border: 1px solid %POPUP_BORDER%; padding: 4px; }
QMenu::item { padding: 6px 22px 6px 12px; border-radius: 4px; }
QMenu::item:selected { background: %ACCENT%; color: white; }
QToolTip { background: %POPUP%; color: %TEXT%; border: 1px solid %POPUP_BORDER%; padding: 6px 8px; }
QDialog { background: %POPUP%; }
QDialog QLabel { color: %TEXT%; }
QHeaderView::section { background: %CARD%; color: %MUTED%; border: none; border-bottom: 1px solid %BORDER%; padding: 6px; }
QTableWidget { gridline-color: %BORDER%; }
QGroupBox { border: 1px solid %BORDER%; border-radius: %RADIUS_L%; margin-top: 14px; padding: 12px; background: %CARD%; color: %TEXT%; }
QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 4px; color: %TEXT%; font-weight: 600; }
QCheckBox, QRadioButton { color: %TEXT%; }
QScrollArea { border: none; background: transparent; }
QSplitter::handle { background: transparent; }
QSlider::groove:horizontal { height: 4px; background: %BORDER%; border-radius: 2px; }
QSlider::handle:horizontal { background: %ACCENT%; width: 16px; margin: -6px 0; border-radius: 8px; }
)";

// One column per palette: light, dark, glass (light), glass (dark).
struct Token {
    const char* key;
    const char* v[4];
};
const Token kTokens[] = {
    {"%BG%", {"#F7F8FA", "#17181B", "transparent", "transparent"}},
    {"%WINDOW%", {"#F7F8FA", "#17181B", "#EEF1FB", "#12131F"}},
    {"%SIDEBAR%", {"#EFF1F5", "#1E1F23", "rgba(255,255,255,0.40)", "rgba(16,18,30,0.46)"}},
    {"%BAR%", {"#EFF1F5", "#1E1F23", "rgba(255,255,255,0.62)", "rgba(16,18,30,0.66)"}},
    {"%CARD%", {"#FFFFFF", "#24262B", "rgba(255,255,255,0.52)", "rgba(255,255,255,0.07)"}},
    {"%INPUT%", {"#FFFFFF", "#1B1C20", "rgba(255,255,255,0.72)", "rgba(0,0,0,0.26)"}},
    {"%BORDER%", {"#DDE1E8", "#34363D", "rgba(255,255,255,0.88)", "rgba(255,255,255,0.14)"}},
    {"%HOVER%", {"#E4E8F0", "#2D3037", "rgba(255,255,255,0.78)", "rgba(255,255,255,0.12)"}},
    {"%SELECTED%", {"#D6E2FB", "#2B3A57", "rgba(47,111,235,0.20)", "rgba(120,160,255,0.26)"}},
    {"%TEXT%", {"#1A1C21", "#ECEDEF", "#141720", "#F3F4F8"}},
    {"%MUTED%", {"#646B78", "#9A9FA8", "#4D5466", "#B1B7C6"}},
    {"%POPUP%", {"#FFFFFF", "#24262B", "#F8F9FD", "#23252F"}},
    {"%POPUP_BORDER%", {"#DDE1E8", "#34363D", "#D5DAE6", "#3A3D4A"}},
    {"%OK%", {"#1E8E3E", "#5BD17D", "#1E8E3E", "#6BE08D"}},
    {"%ACCENT_HOVER%", {"#255BC7", "#3F7CF0", "#255BC7", "#4A86F5"}},
    {"%RADIUS_S%", {"6px", "6px", "10px", "10px"}},
    {"%RADIUS_B%", {"6px", "6px", "14px", "14px"}},
    {"%RADIUS_L%", {"10px", "10px", "18px", "18px"}},
};

int paletteIndex() { return (g_glass ? 2 : 0) + (g_dark ? 1 : 0); }

QColor token(const char* key) {
    for (const Token& t : kTokens)
        if (qstrcmp(t.key, key) == 0) return QColor(t.v[paletteIndex()]);
    return {};
}

void addGlyph(QIcon& icon, Glyph g, const QColor& c, QIcon::State state) {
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
        icon.addPixmap(pm, QIcon::Normal, state);
    }
}

}  // namespace

bool isDark() { return g_dark; }
bool isGlass() { return g_glass; }
QColor accent() { return QColor("#2F6FEB"); }
QColor textColor() { return token("%TEXT%"); }

void applyTheme(const QString& name) {
    g_glass = name.startsWith(QLatin1String("glass"));
    bool dark = name == QLatin1String("dark") || name == QLatin1String("glass-dark");
    if (name == QLatin1String("system")) dark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
    g_dark = dark;
    const int idx = paletteIndex();
    QString css = QString::fromUtf8(kStyle);
    for (const Token& t : kTokens) css.replace(QLatin1String(t.key), QLatin1String(t.v[idx]));
    css.replace(QLatin1String("%ACCENT%"), accent().name());

    // The palette paints whatever QSS does not: keep it opaque (popups, dialogs).
    const QColor window = token("%WINDOW%");
    const QColor text = token("%TEXT%");
    const QColor popup = token("%POPUP%");
    const QColor base = g_glass ? popup : token("%INPUT%");
    QPalette pal;
    pal.setColor(QPalette::Window, window);
    pal.setColor(QPalette::WindowText, text);
    pal.setColor(QPalette::Base, base);
    pal.setColor(QPalette::AlternateBase, window);
    pal.setColor(QPalette::Text, text);
    pal.setColor(QPalette::Button, popup);
    pal.setColor(QPalette::ButtonText, text);
    pal.setColor(QPalette::Highlight, accent());
    pal.setColor(QPalette::HighlightedText, Qt::white);
    pal.setColor(QPalette::ToolTipBase, popup);
    pal.setColor(QPalette::ToolTipText, text);
    pal.setColor(QPalette::PlaceholderText, token("%MUTED%"));
    qApp->setPalette(pal);
    qApp->setStyleSheet(css);
}

QIcon glyphIcon(Glyph g, const QColor& color) {
    QIcon icon;
    addGlyph(icon, g, color.isValid() ? color : textColor(), QIcon::Off);
    return icon;
}

QIcon glyphToggleIcon(Glyph g) {
    QIcon icon;
    addGlyph(icon, g, textColor(), QIcon::Off);
    addGlyph(icon, g, Qt::white, QIcon::On);
    return icon;
}

}  // namespace pcm::ui
