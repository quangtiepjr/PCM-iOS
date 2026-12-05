#include "MainWindow.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <QApplication>
#include <QCloseEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QMenu>
#include <QShortcut>
#include <QStatusBar>

#include "AppController.h"
#include "Pages.h"
#include "Theme.h"
#include "Widgets.h"
#include "device/DeviceManager.h"
#include "input/InputRouter.h"
#include "perf/PerfMonitor.h"
#include "render/VideoWidget.h"

#include <iterator>

namespace pcm::ui {

namespace {
enum PageIndex { kDashboard, kDevices, kMirror, kInput, kKeyMap, kPerf, kSettings, kShortcuts, kAbout };

struct NavItem {
    Glyph g;
    const char* text;
};
const NavItem kNav[] = {
    {Glyph::Home, QT_TRANSLATE_NOOP("pcm::ui::MainWindow", "Tổng quan")},
    {Glyph::Phone, QT_TRANSLATE_NOOP("pcm::ui::MainWindow", "Thiết bị")},
    {Glyph::Screen, QT_TRANSLATE_NOOP("pcm::ui::MainWindow", "Phản chiếu")},
    {Glyph::Mouse, QT_TRANSLATE_NOOP("pcm::ui::MainWindow", "Bàn phím & chuột")},
    {Glyph::Game, QT_TRANSLATE_NOOP("pcm::ui::MainWindow", "Key Mapping")},
    {Glyph::Speed, QT_TRANSLATE_NOOP("pcm::ui::MainWindow", "Hiệu suất")},
    {Glyph::Settings, QT_TRANSLATE_NOOP("pcm::ui::MainWindow", "Cài đặt")},
    {Glyph::Keyboard, QT_TRANSLATE_NOOP("pcm::ui::MainWindow", "Phím tắt")},
};
const NavItem kNavFooter = {Glyph::Info, QT_TRANSLATE_NOOP("pcm::ui::MainWindow", "Giới thiệu & Credits")};
}

MainWindow::MainWindow(AppController* c, QWidget* parent) : QMainWindow(parent), c_(c) {
    setWindowTitle(QStringLiteral("easyMirror"));
    setWindowIcon(QIcon(QStringLiteral(":/branding/logo.png")));
    resize(1280, 820);
    setMinimumSize(900, 600);

    backdrop_ = new Backdrop;  // page colour, or the Liquid Glass colour wash
    auto* central = backdrop_;
    auto* h = new QHBoxLayout(central);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);
    buildSidebar();
    h->addWidget(sidebar_);

    stack_ = new QStackedWidget;
    auto* dashboard = new DashboardPage(c_);
    mirror_ = new MirrorPage(c_);
    keymap_ = new KeyMappingPage(c_);
    auto* settings = new SettingsPage(c_);
    stack_->addWidget(dashboard);
    stack_->addWidget(new DevicesPage(c_));
    stack_->addWidget(mirror_);
    stack_->addWidget(new InputPage(c_));
    stack_->addWidget(keymap_);
    stack_->addWidget(new PerformancePage(c_));
    stack_->addWidget(settings);
    stack_->addWidget(new ShortcutsPage(c_));
    stack_->addWidget(new AboutPage);
    h->addWidget(stack_, 1);
    setCentralWidget(central);

    c_->attachVideo(mirror_->video());

    connect(nav_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0) return;
        navFooter_->clearSelection();
        navFooter_->setCurrentRow(-1);
        stack_->setCurrentIndex(row);
    });
    connect(navFooter_, &QListWidget::itemPressed, this, [this] { goTo(kAbout); });
    connect(navFooter_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row == 0) goTo(kAbout);
    });
    // Arrow keys belong to the iPhone, not the page lists.
    nav_->setFocusPolicy(Qt::NoFocus);
    navFooter_->setFocusPolicy(Qt::NoFocus);
    connect(dashboard, &DashboardPage::navigate, this, [this](int page) { goTo(page); });
    connect(mirror_, &MirrorPage::fullscreenRequested, this, &MainWindow::toggleFullscreen);
    connect(mirror_, &MirrorPage::sendTextRequested, this, &MainWindow::promptSendText);
    connect(settings, &SettingsPage::themeChanged, this, &MainWindow::retheme);
    nav_->setCurrentRow(kDashboard);

    // Status bar
    sbDevice_ = new QLabel(tr("Chưa có iPhone"));
    sbStream_ = new QLabel(tr("Chưa phát"));
    sbControl_ = new QLabel;
    sbStats_ = new QLabel;
    statusBar()->addWidget(sbDevice_);
    statusBar()->addWidget(sbStream_, 1);
    statusBar()->addPermanentWidget(sbControl_);
    statusBar()->addPermanentWidget(sbStats_);

    auto updateDevice = [this] {
        const QString u = c_->devices()->activeUdid();
        sbDevice_->setText(u.isEmpty() || !c_->devices()->hasDevice(u)
                               ? tr("Chưa có iPhone")
                               : QStringLiteral("📱 ") + c_->devices()->device(u).title());
    };
    connect(c_->devices(), &DeviceManager::deviceUpdated, this, updateDevice);
    connect(c_->devices(), &DeviceManager::deviceRemoved, this, updateDevice);
    connect(c_->devices(), &DeviceManager::activeChanged, this, updateDevice);
    connect(c_, &AppController::streamStateChanged, this, [this](const QString& t, bool streaming) {
        sbStream_->setText(t);
        if (streaming && stack_->currentIndex() == kDashboard) goTo(kMirror);
    });
    connect(c_, &AppController::backendStatus, this, [this](const QString& t, bool ready) {
        sbControl_->setText((ready ? QStringLiteral("🖱 ") : QStringLiteral("🖱✕ ")) + t.left(48));
        sbControl_->setToolTip(t);
    });
    connect(c_->perf(), &PerfMonitor::updated, this, [this](const PerfSnapshot& p) {
        if (p.presentFps <= 0) {
            sbStats_->clear();
            return;
        }
        sbStats_->setText(QStringLiteral("%1 FPS  %2 Mb/s  %3")
                              .arg(p.presentFps, 0, 'f', 0)
                              .arg(p.bitrateMbps, 0, 'f', 1)
                              .arg(p.clockValid ? QStringLiteral("%1 ms").arg(p.glassMs, 0, 'f', 0) : QString()));
    });
    connect(c_, &AppController::notify, this, &MainWindow::showNotification);
    connect(c_, &AppController::screenshotSaved, this,
            [this](const QString& path) { showNotification(tr("Đã chụp màn hình"), path); });
    connect(c_->input(), &InputRouter::mappingWarning, this,
            [this](const QString& w) { statusBar()->showMessage(w, 5000); });
    connect(c_->input(), &InputRouter::textRouteInfo, this,
            [this](const QString& w) { statusBar()->showMessage(w, 4000); });
    connect(c_->perf(), &PerfMonitor::qualityChanged, this,
            [this](int, const QString& why) { statusBar()->showMessage(why, 5000); });
    connect(c_, &AppController::mappingChanged, keymap_, [this](bool, const QString&) { mirror_->refreshProfiles(); });

    // Tray
    tray_ = new QSystemTrayIcon(windowIcon(), this);
    auto* menu = new QMenu(this);
    menu->addAction(tr("Hiện easyMirror"), this, [this] {
        showNormal();
        activateWindow();
    });
    menu->addAction(tr("Bắt đầu / dừng phản chiếu"), c_, &AppController::toggleMirroring);
    menu->addSeparator();
    menu->addAction(tr("Thoát"), this, [this] {
        quitting_ = true;
        close();
    });
    tray_->setContextMenu(menu);
    tray_->setToolTip(QStringLiteral("easyMirror"));
    connect(tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::Trigger) {
            showNormal();
            activateWindow();
        }
    });
    tray_->show();

    buildShortcuts();
}

void MainWindow::buildSidebar() {
    sidebar_ = new QWidget;
    sidebar_->setObjectName("sidebar");
    sidebar_->setFixedWidth(232);
    auto* v = new QVBoxLayout(sidebar_);
    v->setContentsMargins(0, 6, 0, 10);
    v->setSpacing(0);
    auto* brand = new QWidget;
    auto* bl = new QHBoxLayout(brand);
    bl->setContentsMargins(18, 14, 12, 14);
    bl->setSpacing(10);
    auto* logo = new QLabel;
    logo->setPixmap(QIcon(QStringLiteral(":/branding/logo.png")).pixmap(QSize(40, 40)));
    logo->setFixedSize(40, 40);
    auto* names = new QVBoxLayout;
    names->setSpacing(0);
    auto* title = new QLabel(QStringLiteral("easyMirror"));
    title->setObjectName("appTitle");
    auto* sub = new QLabel(tr("iPhone trên màn hình PC"));
    sub->setObjectName("appSubtitle");
    names->addWidget(title);
    names->addWidget(sub);
    bl->addWidget(logo);
    bl->addLayout(names, 1);
    v->addWidget(brand);
    nav_ = new QListWidget;
    nav_->setObjectName("nav");
    nav_->setIconSize(QSize(20, 20));
    for (const auto& it : kNav) nav_->addItem(new QListWidgetItem(glyphIcon(it.g), tr(it.text)));
    v->addWidget(nav_, 1);

    // About & Credits sits apart, at the very bottom of the sidebar.
    auto* sep = new QFrame;
    sep->setObjectName("sidebarSep");
    v->addWidget(sep);
    navFooter_ = new QListWidget;
    navFooter_->setObjectName("nav");
    navFooter_->setIconSize(QSize(20, 20));
    navFooter_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navFooter_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navFooter_->addItem(new QListWidgetItem(glyphIcon(kNavFooter.g), tr(kNavFooter.text)));
    navFooter_->setFixedHeight(50);
    v->addWidget(navFooter_);
    auto* version = new QLabel(tr("Phiên bản %1").arg(QApplication::applicationVersion()));
    version->setObjectName("version");
    v->addWidget(version);
}

void MainWindow::goTo(int page) {
    if (page == kAbout) {
        {
            QSignalBlocker b(nav_);
            nav_->clearSelection();
            nav_->setCurrentRow(-1);
        }
        {
            QSignalBlocker b(navFooter_);
            navFooter_->setCurrentRow(0);
        }
        stack_->setCurrentIndex(kAbout);
        return;
    }
    nav_->setCurrentRow(page);
}

void MainWindow::buildShortcuts() {
    auto add = [this](const QKeySequence& seq, auto fn) {
        auto* s = new QShortcut(seq, this);
        s->setContext(Qt::ApplicationShortcut);
        connect(s, &QShortcut::activated, this, fn);
    };
    add(QKeySequence(Qt::Key_F11), [this] { toggleFullscreen(); });
    add(QKeySequence("Ctrl+Alt+F"), [this] { toggleFullscreen(); });
    add(QKeySequence("Ctrl+Alt+H"), [this] { c_->systemAction(control::SystemAction::Home); });
    add(QKeySequence("Ctrl+Alt+M"), [this] {
        auto* v = mirror_->video();
        c_->setMouseLock(!v->mouseLocked());
    });
    add(QKeySequence("Ctrl+Alt+K"), [this] { c_->setMappingEnabled(!c_->settings().mappingEnabled); });
    add(QKeySequence("Ctrl+Alt+O"), [this] { c_->setOverlayKeys(!c_->settings().overlayKeys); });
    add(QKeySequence("Ctrl+Alt+G"), [this] { c_->setGamingMode(!c_->gamingMode()); });
    add(QKeySequence("Ctrl+Alt+S"), [this] { c_->screenshot(); });
    add(QKeySequence("Ctrl+Alt+T"), [this] { promptSendText(); });
}

void MainWindow::toggleFullscreen() {
    fullscreen_ = !fullscreen_;
    sidebar_->setVisible(!fullscreen_);
    statusBar()->setVisible(!fullscreen_);
    mirror_->controlStrip()->setVisible(!fullscreen_);
    if (fullscreen_) {
        wasMaximized_ = isMaximized();
        goTo(kMirror);
        showFullScreen();
        mirror_->video()->setFocus();
    } else if (wasMaximized_) {
        showMaximized();
    } else {
        showNormal();
    }
}

void MainWindow::showNotification(const QString& title, const QString& message) {
    if (!c_->settings().notifications) {
        statusBar()->showMessage(title + ": " + message, 5000);
        return;
    }
    if (tray_ && QSystemTrayIcon::supportsMessages()) tray_->showMessage(title, message, QSystemTrayIcon::Information, 4000);
    statusBar()->showMessage(title + ": " + message, 5000);
}

void MainWindow::promptSendText() {
    bool ok = false;
    const QString text = QInputDialog::getMultiLineText(
        this, tr("Gửi văn bản tới iPhone"),
        tr("Văn bản (hỗ trợ tiếng Việt, emoji khi easyMirror đang chạy). Ô nhập liệu trên iPhone phải đang được chọn:"),
        {}, &ok);
    if (ok && !text.isEmpty()) c_->sendText(text);
    mirror_->video()->setFocus();
}

void MainWindow::retheme() {
    applyTheme(c_->settings().theme);
    const int n = static_cast<int>(std::size(kNav));
    for (int i = 0; i < nav_->count() && i < n; ++i) nav_->item(i)->setIcon(glyphIcon(kNav[i].g));
    if (navFooter_->count() > 0) navFooter_->item(0)->setIcon(glyphIcon(kNavFooter.g));
    mirror_->retheme();
    backdrop_->themeChanged();
}

void MainWindow::changeEvent(QEvent* e) {
    QMainWindow::changeEvent(e);
    // Coming back from Chrome / the taskbar: give the keyboard straight back
    // to the iPhone picture instead of whatever toolbar control had it.
    if (e->type() == QEvent::ActivationChange && isActiveWindow() && stack_->currentWidget() == mirror_ &&
        !QApplication::activeModalWidget() && !QApplication::activePopupWidget())
        mirror_->focusVideo();
}

bool MainWindow::nativeEvent(const QByteArray& type, void* message, qintptr* result) {
#ifdef _WIN32
    if (type == "windows_generic_MSG") {
        const MSG* msg = static_cast<const MSG*>(message);
        // A lone Alt or F10 would put the window into menu mode (no menu bar here),
        // and the next keys would go nowhere. Alt is a game key (free look).
        if (msg->message == WM_SYSCOMMAND && (msg->wParam & 0xFFF0) == SC_KEYMENU && msg->lParam == 0) {
            *result = 0;
            return true;
        }
    }
#endif
    return QMainWindow::nativeEvent(type, message, result);
}

void MainWindow::closeEvent(QCloseEvent* e) {
    if (c_->settings().minimizeToTray && !quitting_ && tray_ && tray_->isVisible()) {
        hide();
        e->ignore();
        return;
    }
    c_->stopMirroring();
    e->accept();
}

}  // namespace pcm::ui
