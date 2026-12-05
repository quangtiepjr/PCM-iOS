// Small reusable UI pieces: cards, metric tiles with sparklines, key capture.
#pragma once

#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

#include <deque>

#include "core/HidUsage.h"

namespace pcm::ui {

QFrame* makeCard(const QString& title, QVBoxLayout** body);
QLabel* mutedLabel(const QString& text);
QLabel* pageTitle(const QString& text);
QWidget* makePage(QWidget* content);  // wraps in a scroll area with page margins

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
