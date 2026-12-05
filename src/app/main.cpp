// easyMirror — iPhone trên màn hình PC
// Entry point: logging, crash handler, theme, main window.
#include <QApplication>
#include <QIcon>
#include <QDir>
#include <QLocale>
#include <QMessageBox>
#include <QSharedMemory>
#include <QStandardPaths>
#include <QTimer>

#include "AppController.h"
#include "AppSettings.h"
#include "CrashHandler.h"
#include "core/Log.h"
#include "perf/SystemTuning.h"
#include "perf/UiWatchdog.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

#ifndef PCM_VERSION
#define PCM_VERSION "0.11.0"
#endif

int main(int argc, char* argv[]) {
    QApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication app(argc, argv);
    QApplication::setApplicationName("easyMirror");
    QApplication::setApplicationVersion(PCM_VERSION);
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/branding/logo.png")));
    QApplication::setQuitOnLastWindowClosed(true);

    // One instance per user: two copies would fight over the same iPhone port.
    QSharedMemory single("easyMirror-single-instance");
    if (!single.create(1)) {
        QMessageBox::information(nullptr, "easyMirror", QObject::tr("easyMirror đang chạy (xem khay hệ thống)."));
        return 0;
    }

    pcm::installCrashHandler(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/crash");
    pcm::AppSettings::migrateFromOldName();
    const pcm::AppSettings boot = pcm::AppSettings::load();
    pcm::log::init(pcm::AppSettings::logDir().toStdString(), boot.verboseLog || app.arguments().contains("--verbose"));
    PCM_INFO("app", "easyMirror {} starting", PCM_VERSION);
    pcm::sys::disableBackgroundThrottling();

    pcm::ui::applyTheme(boot.theme);

    pcm::AppController controller;
    if (const int i = app.arguments().indexOf("--fake-device"); i >= 0 && i + 1 < app.arguments().size()) {
        // Developer switch: stream from tools/fake_device.py instead of an iPhone.
        controller.settings().debugTcpEndpoint = app.arguments().at(i + 1);
    }
    pcm::ui::MainWindow window(&controller);
    window.show();
    pcm::UiWatchdog::start();

    // CI/installer check: start every module, then exit cleanly. A missing DLL
    // makes the process fail before reaching this point.
    if (app.arguments().contains("--smoke-test")) {
        QTimer::singleShot(4000, &app, [&app] {
            PCM_INFO("app", "smoke test OK");
            app.exit(0);
        });
    }

    const int rc = app.exec();
    pcm::UiWatchdog::stop();
    PCM_INFO("app", "exit {}", rc);
    pcm::log::shutdown();
    return rc;
}
