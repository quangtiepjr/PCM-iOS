// Small reusable UI pieces: cards, metric tiles with sparklines, key capture.
#pragma once

#include <QFrame>
#include <QLabel>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <deque>
#include <functional>
#include <initializer_list>

#include "core/HidUsage.h"

namespace pcm::ui {

QFrame* makeCard(const QString& title, QVBoxLayout** body);
QLabel* mutedLabel(const QString& text);
QLabel* pageTitle(const QString& text);
QWidget* makePage(QWidget* content);  // wraps in a scroll area with page margins
// Page title with a small status tag on the right ("✓ Đã lưu"); *status may be null.
QWidget* pageHeader(const QString& title, QLabel** status);
// One shortcut as key caps: "Ctrl+Alt+K" -> [Ctrl] + [Alt] + [K].
QWidget* keyCaps(const QString& combo);

// Settings apply as you change them: watched editors trigger `apply` after a
// short pause (so a dragged slider or typed number applies once), then the
// status label shows "Đã lưu" for a moment.
class AutoApply : public QObject {
public:
    AutoApply(QWidget* owner, std::function<void()> apply, QLabel* status);
    void watch(std::initializer_list<QWidget*> editors);
    void setSuspended(bool on) { suspended_ = on; }  // while loading values into the editors
    void changed();

private:
    std::function<void()> apply_;
    QPointer<QLabel> status_;
    QTimer timer_, statusTimer_;
    bool suspended_ = false;
};

// Background of the main window. Solid themes: the page colour. Liquid Glass:
// soft colour blobs that the translucent sidebar and cards sit on.
class Backdrop : public QWidget {
public:
    explicit Backdrop(QWidget* parent = nullptr);
    void themeChanged();

protected:
    void paintEvent(QPaintEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;

private:
    void rebuild();
    QPixmap art_;     // small blob picture for the current theme
    QPixmap scaled_;  // art_ at the widget's size
};

class Sparkline : public QWidget {
    Q_OBJECT
public:
    explicit Sparkline(QWidget* parent = nullptr);
    void push(double v);
    void setCapacity(int n) { cap_ = n; }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    std::deque<double> v_;
    int cap_ = 120;
};

class MetricTile : public QFrame {
    Q_OBJECT
public:
    MetricTile(const QString& title, const QString& unit, QWidget* parent = nullptr);
    void setValue(double v, int decimals = 1, const QString& detail = {});
    void setText(const QString& text, const QString& detail = {});

private:
    QLabel* value_;
    QLabel* detail_;
    QString unit_;
    Sparkline* spark_;
};

// Click, then press a key or mouse button: emits the HID-based InputCode.
class KeyCaptureButton : public QPushButton {
    Q_OBJECT
public:
    explicit KeyCaptureButton(QWidget* parent = nullptr);
    void setCode(hid::InputCode c);
    hid::InputCode code() const { return code_; }

signals:
    void captured(pcm::hid::InputCode code);

protected:
    void keyPressEvent(QKeyEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void focusOutEvent(QFocusEvent* e) override;

private:
    void finish(hid::InputCode c);
    hid::InputCode code_ = 0;
    bool capturing_ = false;
};

}  // namespace pcm::ui
