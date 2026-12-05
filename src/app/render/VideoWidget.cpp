#include "VideoWidget.h"

#include <QCursor>

#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QWindow>

#include <algorithm>

#include "core/Log.h"

namespace pcm {

VideoWidget::VideoWidget(QWidget* parent) : QWidget(parent) {
    qRegisterMetaType<pcm::control::NormPoint>("pcm::control::NormPoint");
    setAttribute(Qt::WA_NativeWindow);
    setAttribute(Qt::WA_PaintOnScreen);
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumSize(240, 320);

    renderer_ = std::make_unique<D3D11Renderer>();
    const qreal dpr = devicePixelRatioF();
    std::string err;
    if (!renderer_->initialize(reinterpret_cast<HWND>(winId()), static_cast<int>(width() * dpr),
                               static_cast<int>(height() * dpr), &err)) {
        error_ = QString::fromStdString(err);
        PCM_CRITICAL("render", "renderer init failed: {}", err);
        renderer_.reset();
    }
}

VideoWidget::~VideoWidget() {
    setMouseLock(false);
    if (renderer_) renderer_->shutdown();
}

void VideoWidget::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    if (!renderer_) return;
    const qreal dpr = devicePixelRatioF();
    renderer_->resize(static_cast<int>(width() * dpr), static_cast<int>(height() * dpr));
    if (locked_) clipCursorToSelf();
}

void VideoWidget::paintEvent(QPaintEvent*) {
    if (renderer_) renderer_->requestRedraw();
}

void VideoWidget::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    if (!renderer_) return;
    const qreal dpr = devicePixelRatioF();
    renderer_->resize(static_cast<int>(width() * dpr), static_cast<int>(height() * dpr));
}

bool VideoWidget::toVideo(const QPointF& pos, control::NormPoint& out) const {
    if (!renderer_) return false;
    const VideoRect r = renderer_->videoRect();
    if (r.w <= 0 || r.h <= 0) return false;
    const qreal dpr = devicePixelRatioF();
    const float x = static_cast<float>(pos.x() * dpr), y = static_cast<float>(pos.y() * dpr);
    out.x = std::clamp((x - r.x) / r.w, 0.f, 1.f);
    out.y = std::clamp((y - r.y) / r.h, 0.f, 1.f);
    return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
}

void VideoWidget::mousePressEvent(QMouseEvent* e) {
    setFocus(Qt::MouseFocusReason);
    if (locked_) {
        emit lockedButton(e->button(), true);
        return;
    }
    control::NormPoint p;
    if (toVideo(e->position(), p)) emit pointerPressed(p, e->button());
}

void VideoWidget::mouseDoubleClickEvent(QMouseEvent* e) { mousePressEvent(e); }

void VideoWidget::mouseMoveEvent(QMouseEvent* e) {
    if (locked_ || lookCapture_) return;  // deltas come from WM_INPUT
    control::NormPoint p;
    const bool inside = toVideo(e->position(), p);
    const bool down = e->buttons() != Qt::NoButton;
    if (inside || down) emit pointerMoved(p, down);
}

void VideoWidget::mouseReleaseEvent(QMouseEvent* e) {
    if (locked_) {
        emit lockedButton(e->button(), false);
        return;
    }
    control::NormPoint p;
    toVideo(e->position(), p);  // clamped even when released outside
    emit pointerReleased(p, e->button());
}

void VideoWidget::wheelEvent(QWheelEvent* e) {
    wheelAccum_ += e->angleDelta();
    const int v = wheelAccum_.y() / 120;
    const int h = wheelAccum_.x() / 120;
    if (v == 0 && h == 0) return;
    wheelAccum_ -= QPoint(h * 120, v * 120);
    control::NormPoint p;
    // Outside the picture the wheel would scroll whatever sits at the clamped
    // edge of the iPhone screen (e.g. flip Home Screen pages): ignore it.
    if (!toVideo(e->position(), p) && !locked_) return;
    emit wheelScrolled(p, v, h);
}

void VideoWidget::keyPressEvent(QKeyEvent* e) {
    // Escape hatch out of mouse lock that games do not use: Ctrl+Alt.
    if (locked_ && (e->modifiers() & Qt::ControlModifier) && (e->modifiers() & Qt::AltModifier)) {
        setMouseLock(false);
        return;
    }
    emit keyEvent(e->nativeVirtualKey(), e->nativeScanCode(), true, e->isAutoRepeat());
}

void VideoWidget::keyReleaseEvent(QKeyEvent* e) {
    if (e->isAutoRepeat()) return;
    emit keyEvent(e->nativeVirtualKey(), e->nativeScanCode(), false, false);
}

void VideoWidget::focusOutEvent(QFocusEvent* e) {
    QWidget::focusOutEvent(e);
    setLookCapture(false);
    setMouseLock(false);
    emit focusLost();  // release every key/finger so nothing stays pressed on the iPhone
}

void VideoWidget::clipCursorToSelf() {
#ifdef _WIN32
    RECT rc;
    HWND hwnd = reinterpret_cast<HWND>(winId());
    GetClientRect(hwnd, &rc);
    POINT tl{rc.left, rc.top}, br{rc.right, rc.bottom};
    ClientToScreen(hwnd, &tl);
    ClientToScreen(hwnd, &br);
    RECT clip{tl.x, tl.y, br.x, br.y};
    ClipCursor(&clip);
#endif
}

bool VideoWidget::registerRawMouse(bool on) {
#ifdef _WIN32
    RAWINPUTDEVICE rid{};
    rid.usUsagePage = 0x01;  // generic desktop
    rid.usUsage = 0x02;      // mouse
    rid.dwFlags = on ? 0 : RIDEV_REMOVE;
    rid.hwndTarget = on ? reinterpret_cast<HWND>(winId()) : nullptr;
    if (!RegisterRawInputDevices(&rid, 1, sizeof(rid))) {
        if (on) PCM_WARN("input", "RegisterRawInputDevices failed: {}", static_cast<unsigned long>(GetLastError()));
        return false;
    }
#else
    (void)on;
#endif
    return true;
}

void VideoWidget::setMouseLock(bool on) {
    if (on == locked_) return;
    if (on) {
        if (lookCapture_) setLookCapture(false);
        if (!registerRawMouse(true)) return;
        setFocus(Qt::OtherFocusReason);
        setCursor(Qt::BlankCursor);
        clipCursorToSelf();
    } else {
        registerRawMouse(false);
#ifdef _WIN32
        ClipCursor(nullptr);
#endif
        unsetCursor();
    }
    locked_ = on;
    emit mouseLockChanged(on);
}

void VideoWidget::setLookCapture(bool on) {
    if (on == lookCapture_ || locked_) return;
    if (on) {
        if (!registerRawMouse(true)) return;
        captureCursorPos_ = QCursor::pos();
        setCursor(Qt::BlankCursor);
#ifdef _WIN32
        // Pin the hidden cursor where the drag started; raw deltas keep coming.
        const RECT pin{captureCursorPos_.x(), captureCursorPos_.y(), captureCursorPos_.x() + 1, captureCursorPos_.y() + 1};
        ClipCursor(&pin);
#endif
    } else {
        registerRawMouse(false);
#ifdef _WIN32
        ClipCursor(nullptr);
#endif
        unsetCursor();
        QCursor::setPos(captureCursorPos_);
    }
    lookCapture_ = on;
}

bool VideoWidget::nativeEvent(const QByteArray& type, void* message, qintptr* result) {
#ifdef _WIN32
    if ((locked_ || lookCapture_) && type == "windows_generic_MSG") {
        const MSG* msg = static_cast<const MSG*>(message);
        if (msg->message == WM_INPUT) {
            RAWINPUT raw{};
            UINT size = sizeof(raw);
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(msg->lParam), RID_INPUT, &raw, &size,
                                sizeof(RAWINPUTHEADER)) != static_cast<UINT>(-1) &&
                raw.header.dwType == RIM_TYPEMOUSE && !(raw.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
                const LONG dx = raw.data.mouse.lLastX, dy = raw.data.mouse.lLastY;
                if (dx || dy) emit rawMouseDelta(static_cast<int>(dx), static_cast<int>(dy));
            }
        }
    }
#endif
    return QWidget::nativeEvent(type, message, result);
}

}  // namespace pcm
