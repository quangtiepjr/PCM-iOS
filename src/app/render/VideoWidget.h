// Native child window hosting the D3D11 swap chain. Captures mouse/keyboard
// on the mirrored picture and maps positions to normalised video coordinates.
#pragma once

#include <QWidget>

#include <memory>

#include "QtMetaTypes.h"
#include "core/ControlTypes.h"
#include "render/D3D11Renderer.h"

namespace pcm {

class VideoWidget : public QWidget {
    Q_OBJECT
public:
    explicit VideoWidget(QWidget* parent = nullptr);
    ~VideoWidget() override;

    D3D11Renderer* renderer() const { return renderer_.get(); }
    QString rendererError() const { return error_; }
    QPaintEngine* paintEngine() const override { return nullptr; }

    void setMouseLock(bool on);
    bool mouseLocked() const { return locked_; }
    // Hold-to-turn camera (e.g. right mouse held): hide and pin the cursor and
    // read raw mouse deltas, so turning never stops at the screen edge. Unlike
    // setMouseLock this is not shooting mode; buttons keep their normal events.
    void setLookCapture(bool on);
    // Logical widget position -> normalised displayed-video position.
    bool toVideo(const QPointF& pos, control::NormPoint& out) const;

signals:
    void pointerPressed(pcm::control::NormPoint p, Qt::MouseButton button);
    void pointerMoved(pcm::control::NormPoint p, bool buttonsDown);
    void pointerReleased(pcm::control::NormPoint p, Qt::MouseButton button);
    void wheelScrolled(pcm::control::NormPoint p, int vSteps, int hSteps);
    void keyEvent(quint32 vk, quint32 scanCode, bool down, bool autoRepeat);
    void rawMouseDelta(int dx, int dy);
    void lockedButton(Qt::MouseButton button, bool down);
    void mouseLockChanged(bool locked);
    void focusLost();

protected:
    void resizeEvent(QResizeEvent* e) override;
    void paintEvent(QPaintEvent* e) override;
    void showEvent(QShowEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void keyReleaseEvent(QKeyEvent* e) override;
    void focusOutEvent(QFocusEvent* e) override;
    bool focusNextPrevChild(bool) override { return false; }  // Tab goes to the iPhone
    bool nativeEvent(const QByteArray& type, void* message, qintptr* result) override;

private:
    void clipCursorToSelf();
    bool registerRawMouse(bool on);

    std::unique_ptr<D3D11Renderer> renderer_;
    QString error_;
    bool locked_ = false;
    bool lookCapture_ = false;
    QPoint captureCursorPos_;
    QPoint wheelAccum_;
};

}  // namespace pcm
