#include "Widgets.h"

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QWheelEvent>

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

QWidget* pageHeader(const QString& title, QLabel** status) {
    auto* w = new QWidget;
    auto* h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    h->addWidget(pageTitle(title));
    h->addStretch();
    auto* tag = new QLabel;
    tag->setObjectName("savedTag");
    h->addWidget(tag, 0, Qt::AlignBottom);
    if (status) *status = tag;
    return w;
}

QWidget* keyCaps(const QString& combo) {
    auto* w = new QWidget;
    auto* h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(4);
    // "F11 | Ctrl+Alt+F" = alternatives; "Ctrl+Alt+F" = keys pressed together.
    const QStringList alternatives = combo.split(QLatin1Char('|'));
    for (int a = 0; a < alternatives.size(); ++a) {
        if (a > 0) {
            auto* orLbl = new QLabel(QObject::tr("hoặc"));
            orLbl->setProperty("muted", true);
            h->addWidget(orLbl);
        }
        const QStringList keys = alternatives[a].trimmed().split(QLatin1Char('+'));
        for (int i = 0; i < keys.size(); ++i) {
            if (i > 0) {
                auto* plus = new QLabel(QStringLiteral("+"));
                plus->setProperty("muted", true);
                h->addWidget(plus);
            }
            auto* cap = new QLabel(keys[i].trimmed());
            cap->setObjectName("keycap");
            h->addWidget(cap);
        }
    }
    h->addStretch();
    return w;
}

AutoApply::AutoApply(QWidget* owner, std::function<void()> apply, QLabel* status)
    : QObject(owner), apply_(std::move(apply)), status_(status) {
    timer_.setSingleShot(true);
    timer_.setInterval(350);
    connect(&timer_, &QTimer::timeout, this, [this] {
        apply_();
        if (status_) {
            status_->setText(QObject::tr("✓ Đã lưu"));
            statusTimer_.start();
        }
    });
    statusTimer_.setSingleShot(true);
    statusTimer_.setInterval(1800);
    connect(&statusTimer_, &QTimer::timeout, this, [this] {
        if (status_) status_->clear();
    });
}

void AutoApply::changed() {
    if (!suspended_) timer_.start();
}

void AutoApply::watch(std::initializer_list<QWidget*> editors) {
    for (QWidget* w : editors) {
        if (auto* cb = qobject_cast<QComboBox*>(w)) {
            connect(cb, &QComboBox::currentIndexChanged, this, [this] { changed(); });
        } else if (auto* b = qobject_cast<QAbstractButton*>(w)) {
            connect(b, &QAbstractButton::toggled, this, [this] { changed(); });
        } else if (auto* sl = qobject_cast<QSlider*>(w)) {
            connect(sl, &QSlider::valueChanged, this, [this] { changed(); });
        } else if (auto* sb = qobject_cast<QSpinBox*>(w)) {
            sb->setKeyboardTracking(false);  // typed numbers apply when complete, arrows at once
            connect(sb, &QSpinBox::valueChanged, this, [this] { changed(); });
        } else if (auto* ds = qobject_cast<QDoubleSpinBox*>(w)) {
            ds->setKeyboardTracking(false);
            connect(ds, &QDoubleSpinBox::valueChanged, this, [this] { changed(); });
        } else if (auto* le = qobject_cast<QLineEdit*>(w)) {
            connect(le, &QLineEdit::editingFinished, this, [this] { changed(); });
        }
    }
}

Backdrop::Backdrop(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_OpaquePaintEvent);  // paints every pixel itself
    rebuild();
}

void Backdrop::themeChanged() {
    rebuild();
    update();
}

void Backdrop::rebuild() {
    scaled_ = {};
    art_ = {};
    if (!isGlass()) return;
    // Small, blurry-by-nature picture: radial blobs on a diagonal wash. It is
    // scaled up to the window, which keeps resizing cheap.
    const QSize sz(640, 400);
    QPixmap pm(sz);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = isDark();
    QLinearGradient wash(0, 0, sz.width(), sz.height());
    wash.setColorAt(0, dark ? QColor("#0B0E1C") : QColor("#EAF0FF"));
    wash.setColorAt(1, dark ? QColor("#1A0F2A") : QColor("#F6ECFF"));
    p.fillRect(pm.rect(), wash);
    struct Blob {
        double x, y, r;
        const char* light;
        const char* darkc;
        int alpha;
    };
    const Blob blobs[] = {
        {0.10, 0.15, 0.55, "#6F9BFF", "#2C55D8", 170},
        {0.88, 0.10, 0.50, "#C597FF", "#7434D6", 150},
        {0.72, 0.88, 0.60, "#6FE0FF", "#0C86B0", 140},
        {0.22, 0.95, 0.45, "#FFB0D8", "#B03A8C", 120},
        {0.50, 0.45, 0.35, "#FFFFFF", "#3B2A7A", dark ? 70 : 90},
    };
    p.setPen(Qt::NoPen);
    for (const Blob& b : blobs) {
        const QPointF c(b.x * sz.width(), b.y * sz.height());
        const double r = b.r * sz.width();
        QColor inner(dark ? b.darkc : b.light);
        inner.setAlpha(b.alpha);
        QColor outer = inner;
        outer.setAlpha(0);
        QRadialGradient g(c, r);
        g.setColorAt(0, inner);
        g.setColorAt(1, outer);
        p.setBrush(g);
        p.drawEllipse(c, r, r);
    }
    p.end();
    art_ = pm;
}

void Backdrop::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    scaled_ = {};
}

void Backdrop::paintEvent(QPaintEvent* e) {
    QPainter p(this);
    if (art_.isNull()) {
        p.fillRect(e->rect(), palette().color(QPalette::Window));
        return;
    }
    const qreal dpr = devicePixelRatio();
    const QSize px = (QSizeF(size()) * dpr).toSize();
    if (scaled_.size() != px) {
        scaled_ = art_.scaled(px, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        scaled_.setDevicePixelRatio(dpr);
    }
    const QRect r = e->rect();
    p.drawPixmap(r, scaled_, QRectF(QPointF(r.topLeft()) * dpr, QSizeF(r.size()) * dpr).toRect());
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
