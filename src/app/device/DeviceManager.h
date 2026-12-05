// Device Detection Module + iOS Communication Module (lockdown side).
//
// * Detection: libimobiledevice event subscription (usbmuxd) plus a periodic
//   reconcile poll, so hot-plug works even if an event is missed or the Apple
//   service restarts.
// * Information: lockdownd values from a paired session.
// * Pairing: lockdownd_pair with the "Trust This Computer?" dialog; pair
//   records are stored by Apple Mobile Device Service, never by easyMirror.
#pragma once

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QString>
#include <QThreadPool>
#include <QTimer>

#include <libimobiledevice/libimobiledevice.h>

#include <atomic>

#include "AppleSupport.h"
#include "DeviceInfo.h"

namespace pcm {

class DeviceManager : public QObject {
    Q_OBJECT
public:
    explicit DeviceManager(QObject* parent = nullptr);
    ~DeviceManager() override;

    bool start(QString* error);
    void stop();

    QList<DeviceInfo> devices() const { return devices_.values(); }
    bool hasDevice(const QString& udid) const { return devices_.contains(udid); }
    DeviceInfo device(const QString& udid) const { return devices_.value(udid); }

    QString activeUdid() const { return active_; }
    void setActive(const QString& udid);

    void pair(const QString& udid);
    void refresh(const QString& udid);

    static QString maskUdid(const QString& udid);

signals:
    void deviceAdded(const QString& udid);
    void deviceRemoved(const QString& udid);
    void deviceUpdated(const QString& udid);
    void deviceReady(const QString& udid);  // paired and info loaded
    void activeChanged(const QString& udid);
    void serviceProblem(const QString& message);

private:
    static void eventCallback(const idevice_event_t* event, void* userData);
    void handleAdded(const QString& udid);
    void handleRemoved(const QString& udid);
    void reconcile();
    void applyDeviceList(int error, const QSet<QString>& present, const AppleSupportStatus& st);
    void refreshBattery();
    void apply(const DeviceInfo& info);

    // Run on pool_ threads; results are posted back to the GUI thread.
    DeviceInfo queryInfo(const QString& udid, bool batteryOnly, const DeviceInfo& base);
    void pairBlocking(const QString& udid);
    bool isPresent(const QString& udid) const;  // thread-safe

    QHash<QString, DeviceInfo> devices_;
    QString active_;
    QTimer pollTimer_;
    QTimer batteryTimer_;
    QThreadPool pool_;
    bool subscribed_ = false;
    bool serviceWarned_ = false;
    bool reconciling_ = false;  // a device-list query is running on a worker
    QHash<QString, bool> pairing_;  // udid -> pairing in progress (GUI thread only)
    mutable QMutex presentMutex_;
    QSet<QString> present_;         // mirror of devices_ keys for worker threads
    std::atomic<bool> stopping_{false};
};

}  // namespace pcm
