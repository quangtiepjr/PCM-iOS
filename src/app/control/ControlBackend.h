// Keyboard & Mouse Input Module — output side. A ControlBackend is a
// *legitimate* way of producing input on a non-jailbroken iPhone:
//
//   HidBridgeBackend  — external BLE HID accessory (ESP32-S3 / nRF52840)
//   WinBleHidBackend  — the PC's own Bluetooth adapter acting as BLE HID (experimental)
//   WdaBackend        — WebDriverAgent/XCUITest over usbmux (Developer Mode)
//   ViewOnlyBackend   — mirroring only
//
// No backend sends touch events over the plain USB connection: iOS offers no
// such channel (docs/COMPONENTS.md §5).
#pragma once

#include <QMutex>
#include <QObject>
#include <QString>

#include "core/ControlTypes.h"

Q_DECLARE_METATYPE(pcm::control::BackendState)

namespace pcm {

class ControlBackend : public QObject {
    Q_OBJECT
public:
    explicit ControlBackend(QObject* parent = nullptr) : QObject(parent) {
        qRegisterMetaType<pcm::control::BackendState>("pcm::control::BackendState");
    }
    ~ControlBackend() override = default;

    virtual QString id() const = 0;
    virtual QString displayName() const = 0;
    virtual control::Capabilities capabilities() const = 0;
    virtual bool start() = 0;
    virtual void stop() = 0;

    control::BackendState state() const {
        QMutexLocker l(&m_);
        return state_;
    }
    QString status() const {
        QMutexLocker l(&m_);
        return status_;
    }

    // Size of the iPhone UI as currently displayed, in points (rotation applied).
    virtual void setScreenGeometry(double /*widthPt*/, double /*heightPt*/) {}
    virtual void touch(const control::TouchCmd& cmd) = 0;
    virtual void scroll(control::NormPoint /*at*/, int /*vSteps*/, int /*hSteps*/) {}
    virtual void key(uint8_t /*hidUsage*/, bool /*down*/) {}
    virtual void consumerKey(uint16_t /*usage*/) {}
    virtual bool typeText(const QString& /*text*/) { return false; }  // true if handled natively
    virtual void systemAction(control::SystemAction /*a*/) {}
    virtual void hover(control::NormPoint /*p*/) {}
    virtual void releaseAll() {}
    virtual double inputLatencyEstimateMs() const { return capabilities().typicalLatencyMs; }

signals:
    void stateChanged(pcm::control::BackendState state, const QString& status);
    void notice(const QString& message);

protected:
    void setState(control::BackendState s, const QString& status) {
        {
            QMutexLocker l(&m_);
            if (state_ == s && status_ == status) return;
            state_ = s;
            status_ = status;
        }
        emit stateChanged(s, status);
    }

private:
    mutable QMutex m_;
    control::BackendState state_ = control::BackendState::Disabled;
    QString status_;
};

class ViewOnlyBackend final : public ControlBackend {
    Q_OBJECT
public:
    using ControlBackend::ControlBackend;
    QString id() const override { return QStringLiteral("none"); }
    QString displayName() const override { return tr("Chỉ xem (không điều khiển)"); }
    control::Capabilities capabilities() const override { return {}; }
    bool start() override {
        setState(control::BackendState::Ready, tr("Chế độ chỉ xem"));
        return true;
    }
    void stop() override { setState(control::BackendState::Disabled, {}); }
    void touch(const control::TouchCmd&) override {}
};

}  // namespace pcm
