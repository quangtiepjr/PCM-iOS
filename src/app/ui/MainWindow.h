#pragma once

#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QStackedWidget>
#include <QSystemTrayIcon>

namespace pcm {

class AppController;

namespace ui {

class MirrorPage;
class KeyMappingPage;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(AppController* c, QWidget* parent = nullptr);

    MirrorPage* mirrorPage() const { return mirror_; }

protected:
    void closeEvent(QCloseEvent* e) override;
    void changeEvent(QEvent* e) override;
    bool nativeEvent(const QByteArray& type, void* message, qintptr* result) override;

private:
    void buildSidebar();
    void buildShortcuts();
    void toggleFullscreen();
    void showNotification(const QString& title, const QString& message);
    void promptSendText();
    void retheme();

    AppController* c_;
    QWidget* sidebar_ = nullptr;
    QListWidget* nav_ = nullptr;
    QStackedWidget* stack_ = nullptr;
    MirrorPage* mirror_ = nullptr;
    KeyMappingPage* keymap_ = nullptr;
    QSystemTrayIcon* tray_ = nullptr;
    QLabel *sbDevice_, *sbStream_, *sbStats_, *sbControl_;
    bool fullscreen_ = false;
    bool wasMaximized_ = false;
    bool quitting_ = false;
};

}  // namespace ui
}  // namespace pcm
