#include "Widgets.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>

#include <algorithm>

#include "Theme.h"

namespace pcm::ui {

QFrame* makeCard(const QString& title, QVBoxLayout** body) {
    auto* card = new QFrame;
    card->setObjectName("card");
    auto* l = new QVBoxLayout(card);
    l->setContentsMargins(16, 14, 16, 14);
    l->setSpacing(8);
    if (!title.isEmpty()) {
        auto* t = new QLabel(title);
        t->setObjectName("cardTitle");
        l->addWidget(t);
    }
    if (body) *body = l;
    return card;
}

QLabel* mutedLabel(const QString& text) {
    auto* l = new QLabel(text);
    l->setProperty("muted", true);
    l->setWordWrap(true);
    return l;
}

QLabel* pageTitle(const QString& text) {
    auto* l = new QLabel(text);
    l->setObjectName("pageTitle");
    return l;
}

QWidget* makePage(QWidget* content) {
    content->setObjectName("page");
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);
    return scroll;
}

Sparkline::Sparkline(QWidget* parent) : QWidget(parent) { setMinimumHeight(34); }

void Sparkline::push(double v) {
    v_.push_back(v);
    while (static_cast<int>(v_.size()) > cap_) v_.pop_front();
    update();
}

void Sparkline::paintEvent(QPaintEvent*) {
    if (v_.size() < 2) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double mx = std::max(1e-6, *std::max_element(v_.begin(), v_.end()));
    const double w = width(), h = height() - 2;
    QPainterPath path;
    for (size_t i = 0; i < v_.size(); ++i) {
        const double x = w * static_cast<double>(i) / static_cast<double>(cap_ - 1);
        const double y = 1 + h - h * (v_[i] / mx);
        i == 0 ? path.moveTo(x, y) : path.lineTo(x, y);
    }
    QColor c = accent();
    p.setPen(QPen(c, 1.6));
    p.drawPath(path);
    QPainterPath fill = path;
    fill.lineTo(w * static_cast<double>(v_.size() - 1) / static_cast<double>(cap_ - 1), h + 1);
    fill.lineTo(0, h + 1);
    c.setAlpha(40);
    p.fillPath(fill, c);
}

MetricTile::MetricTile(const QString& title, const QString& unit, QWidget* parent) : QFrame(parent), unit_(unit) {
    setObjectName("card");
    auto* l = new QVBoxLayout(this);
    l->setContentsMargins(14, 12, 14, 10);
    l->setSpacing(2);
    l->addWidget(mutedLabel(title));
    value_ = new QLabel("—");
    value_->setObjectName("metricValue");
    l->addWidget(value_);
    detail_ = mutedLabel({});
    l->addWidget(detail_);
    spark_ = new Sparkline;
    l->addWidget(spark_);
    setMinimumWidth(180);
}

void MetricTile::setValue(double v, int decimals, const QString& detail) {
    value_->setText(QString::number(v, 'f', decimals) + (unit_.isEmpty() ? QString() : " " + unit_));
    detail_->setText(detail);
    spark_->push(v);
}

void MetricTile::setText(const QString& text, const QString& detail) {
    value_->setText(text);
    detail_->setText(detail);
}

KeyCaptureButton::KeyCaptureButton(QWidget* parent) : QPushButton(parent) {
    setFocusPolicy(Qt::StrongFocus);
    setMinimumWidth(110);
    setCode(0);
    setToolTip(tr("Bấm rồi nhấn phím, nút chuột hoặc lăn chuột. Ctrl+Backspace để bỏ gán."));
    connect(this, &QPushButton::clicked, this, [this] {
        capturing_ = true;
        setText(tr("Nhấn phím…"));
        setFocus();
    });
}

void KeyCaptureButton::setCode(hid::InputCode c) {
    code_ = c;
    setText(c ? QString::fromStdString(hid::name(c)) : tr("(chưa gán)"));
}

void KeyCaptureButton::finish(hid::InputCode c) {
    capturing_ = false;
    setCode(c);
    emit captured(c);
}

void KeyCaptureButton::keyPressEvent(QKeyEvent* e) {
    if (!capturing_) {
        QPushButton::keyPressEvent(e);
        return;
    }
    if (e->key() == Qt::Key_Backspace && e->modifiers() == Qt::ControlModifier) {
        finish(0);  // Ctrl+Backspace clears the binding
        return;
    }
    const uint8_t u = hid::fromWindowsVk(e->nativeVirtualKey(), e->nativeScanCode());
    if (u) finish(u);
}

void KeyCaptureButton::mousePressEvent(QMouseEvent* e) {
    if (!capturing_) {
        QPushButton::mousePressEvent(e);
        return;
    }
    switch (e->button()) {
        case Qt::LeftButton: finish(hid::kMouseLeft); break;
        case Qt::RightButton: finish(hid::kMouseRight); break;
        case Qt::MiddleButton: finish(hid::kMouseMiddle); break;
        case Qt::BackButton: finish(hid::kMouseX1); break;
        case Qt::ForwardButton: finish(hid::kMouseX2); break;
        default: break;
    }
}

void KeyCaptureButton::wheelEvent(QWheelEvent* e) {
    if (!capturing_) {
        QPushButton::wheelEvent(e);
        return;
    }
    const int dy = e->angleDelta().y();
    if (dy != 0) finish(dy > 0 ? hid::kWheelUp : hid::kWheelDown);
    e->accept();
}

void KeyCaptureButton::focusOutEvent(QFocusEvent* e) {
    if (capturing_) {
        capturing_ = false;
        setCode(code_);
    }
    QPushButton::focusOutEvent(e);
}

}  // namespace pcm::ui
