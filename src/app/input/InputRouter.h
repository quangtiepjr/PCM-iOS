// Keyboard & Mouse Input Module (routing) + Key Mapping Module (runtime).
// Decides, per event, whether it is handled by the active key-mapping profile
// or forwarded directly (click = tap, keys = HID keyboard, wheel = scroll).
#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include "control/ControlBackend.h"
#include "core/MappingEngine.h"

namespace pcm {

class StreamSession;

class InputRouter : public QObject {
    Q_OBJECT
public:
    enum class RightClick { LongPress = 0, Back = 1, Home = 2, None = 3 };

    explicit InputRouter(QObject* parent = nullptr);

    void setBackend(ControlBackend* backend);
    void setSession(StreamSession* session) { session_ = session; }
    // displayed picture size in pixels, iPhone UI size in points (portrait)
    void setDisplayGeometry(int dispW, int dispH, double portraitPtW, double portraitPtH);

    void setMappingActive(bool on);
    bool mappingActive() const { return mappingActive_; }
    void setProfile(const mapping::Profile& p);
    const mapping::Profile& profile() const { return engine_.profile(); }

    void setCtrlAsCommand(bool on) { ctrlAsCmd_ = on; }
    void setRightClick(RightClick r) { rightClick_ = r; }
    void setHoverFollow(bool on) { hoverFollow_ = on; }
    void setLookSensitivity(double x, double y) {
        lookScaleX_ = x;
        lookScaleY_ = y;
    }
    void setMouseLocked(bool on);

    void beginCalibrationPick() { calibrating_ = true; }
    // Latency test: synthesises a finger without key mapping.
    void probeTouch(control::NormPoint p, bool down);

public slots:
    void onPointerPressed(pcm::control::NormPoint p, Qt::MouseButton b);
    void onPointerMoved(pcm::control::NormPoint p, bool buttonsDown);
    void onPointerReleased(pcm::control::NormPoint p, Qt::MouseButton b);
    void onWheel(pcm::control::NormPoint p, int vSteps, int hSteps);
    void onKey(quint32 vk, quint32 scanCode, bool down, bool autoRepeat);
    void onRawMouse(int dx, int dy);
    void onLockedButton(Qt::MouseButton b, bool down);
    void onFocusLost();
    void sendText(const QString& text);
    void systemAction(pcm::control::SystemAction a);
    void onTextPasteResult(bool ok);

signals:
    void mappingWarning(const QString& message);
    void mouseLockToggleRequested();  // the profile's shooting-mode key (BlueStacks: F1)
    void mouseLockOffRequested();     // a key that opens a menu left shooting mode
    void lookCaptureRequested(bool on);  // hold-to-turn camera started / ended
    void calibrationPicked(pcm::control::NormPoint p);
    void textRouteInfo(const QString& message);

private:
    void tick();
    void forwardTouch(const control::TouchCmd& c);
    static hid::InputCode mouseCode(Qt::MouseButton b);
    void typeAsciiViaHid(const QString& text);
    void flushWarnings();  // shows each distinct warning at most every few seconds
    void afterMappingEvent();  // capture/unlock requests + warnings + tick

    QPointer<ControlBackend> backend_;
    StreamSession* session_ = nullptr;
    mapping::MappingEngine engine_;
    QTimer tick_;
    QTimer longPress_;
    bool mappingActive_ = false;
    bool ctrlAsCmd_ = true;
    bool hoverFollow_ = true;
    bool calibrating_ = false;
    bool mouseLocked_ = false;
    bool leftDown_ = false;
    double lookScaleX_ = 1.0, lookScaleY_ = 1.0;
    bool lookCapture_ = false;  // mouse captured for a hold-to-turn camera
    double lookRemX_ = 0, lookRemY_ = 0;
    RightClick rightClick_ = RightClick::LongPress;
    control::NormPoint longPressPoint_;
    QString pendingPaste_;
    QHash<QString, qint64> warnedAt_;
    QElapsedTimer warnClock_;
};

}  // namespace pcm
