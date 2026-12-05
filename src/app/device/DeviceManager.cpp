#include "DeviceManager.h"

#include <QCoreApplication>
#include <QPointer>
#include <QSet>
#include <QThread>
#include <QThreadPool>

#include "AppleSupport.h"
#include "IosHandles.h"
#include "ProductNames.h"
#include "core/Log.h"

namespace pcm {

namespace {
constexpr const char* kLabel = "easyMirror";
constexpr const char* kLog = "device";

QString qs(const std::optional<std::string>& s) {
    return s ? QString::fromStdString(*s) : QString();
}

PairState pairStateFrom(lockdownd_error_t e) {
    switch (e) {
        case LOCKDOWN_E_SUCCESS: return PairState::Paired;
        case LOCKDOWN_E_PASSWORD_PROTECTED: return PairState::Locked;
        case LOCKDOWN_E_USER_DENIED_PAIRING: return PairState::Denied;
        case LOCKDOWN_E_PAIRING_DIALOG_RESPONSE_PENDING: return PairState::WaitingForTrust;
        case LOCKDOWN_E_INVALID_HOST_ID: return PairState::NotPaired;
        default: return PairState::Error;
    }
}
}  // namespace

QString pairStateText(PairState s) {
    switch (s) {
        case PairState::Unknown: return QObject::tr("Đang kiểm tra");
        case PairState::NotPaired: return QObject::tr("Chưa tin cậy máy tính này");
        case PairState::WaitingForTrust: return QObject::tr("Chạm \"Tin cậy\" trên iPhone");
        case PairState::Locked: return QObject::tr("Mở khóa iPhone để tiếp tục");
        case PairState::Denied: return QObject::tr("Đã chọn \"Không tin cậy\"");
        case PairState::Paired: return QObject::tr("Đã ghép nối");
        case PairState::Error: return QObject::tr("Lỗi ghép nối");
    }
    return {};
}

int DeviceInfo::iosMajor() const {
    bool ok = false;
    const int v = iosVersion.section('.', 0, 0).toInt(&ok);
    return ok ? v : 0;
}

QString DeviceInfo::title() const {
    if (!name.isEmpty()) return name;
    if (!marketingName.isEmpty()) return marketingName;
    return DeviceManager::maskUdid(udid);
}

DeviceManager::DeviceManager(QObject* parent) : QObject(parent) {
    qRegisterMetaType<DeviceInfo>("pcm::DeviceInfo");
    pool_.setMaxThreadCount(2);
    pollTimer_.setInterval(2000);
    connect(&pollTimer_, &QTimer::timeout, this, &DeviceManager::reconcile);
    batteryTimer_.setInterval(30000);
    connect(&batteryTimer_, &QTimer::timeout, this, &DeviceManager::refreshBattery);
}

DeviceManager::~DeviceManager() {
    stopping_.store(true);
    stop();
    pool_.waitForDone(8000);
}

bool DeviceManager::start(QString* error) {
    if (!subscribed_) {
        // idevice_event_subscribe is deprecated in libimobiledevice 1.4 in favour of
        // idevice_events_subscribe, but present in every release we support.
        const idevice_error_t e = idevice_event_subscribe(&DeviceManager::eventCallback, this);
        if (e != IDEVICE_E_SUCCESS) {
            PCM_WARN(kLog, "idevice_event_subscribe failed: {}", static_cast<int>(e));
            if (error) *error = tr("Không đăng ký được sự kiện usbmuxd (mã %1)").arg(static_cast<int>(e));
        } else {
            subscribed_ = true;
        }
    }
    pollTimer_.start();
    batteryTimer_.start();
    reconcile();
    return subscribed_;
}

void DeviceManager::stop() {
    pollTimer_.stop();
    batteryTimer_.stop();
    if (subscribed_) {
        idevice_event_unsubscribe();
        subscribed_ = false;
    }
}

void DeviceManager::eventCallback(const idevice_event_t* event, void* userData) {
    auto* self = static_cast<DeviceManager*>(userData);
    if (!event || !event->udid) return;
    if (event->conn_type != CONNECTION_USBMUXD) return;  // easyMirror is a cable-first tool
    const QString udid = QString::fromUtf8(event->udid);
    const int type = static_cast<int>(event->event);
    QMetaObject::invokeMethod(
        self,
        [self, udid, type] {
            if (type == IDEVICE_DEVICE_ADD) self->handleAdded(udid);
            else if (type == IDEVICE_DEVICE_REMOVE) self->handleRemoved(udid);
            else if (type == IDEVICE_DEVICE_PAIRED) self->refresh(udid);
        },
        Qt::QueuedConnection);
}

void DeviceManager::reconcile() {
    // usbmuxd can be slow to answer (busy Apple Mobile Device Service, another
    // tool talking to the phone): ask from a worker so the UI never waits.
    if (reconciling_ || stopping_.load()) return;
    reconciling_ = true;
    QPointer<DeviceManager> self(this);
    QThreadPool::globalInstance()->start([self] {
        idevice_info_t* list = nullptr;
        int count = 0;
        const idevice_error_t e = idevice_get_device_list_extended(&list, &count);
        QSet<QString> present;
        AppleSupportStatus st;
        if (e == IDEVICE_E_SUCCESS) {
            for (int i = 0; i < count; ++i) {
                if (!list[i] || !list[i]->udid) continue;
                if (list[i]->conn_type != CONNECTION_USBMUXD) continue;
                present.insert(QString::fromUtf8(list[i]->udid));
            }
            idevice_device_list_extended_free(list);
        } else {
            st = checkAppleSupport();
        }
        QMetaObject::invokeMethod(qApp, [self, e, present, st] {
            if (self) self->applyDeviceList(static_cast<int>(e), present, st);
        });
    });
}

void DeviceManager::applyDeviceList(int error, const QSet<QString>& present, const AppleSupportStatus& st) {
    reconciling_ = false;
    if (stopping_.load()) return;
    if (error != IDEVICE_E_SUCCESS) {
        // usbmuxd (Apple Mobile Device Service) not reachable.
        if (!serviceWarned_) {
            PCM_WARN(kLog, "device list failed ({}), {}", error, st.detail.toStdString());
            emit serviceProblem(st.detail);
            serviceWarned_ = true;
        }
        for (const auto& udid : devices_.keys()) handleRemoved(udid);
        return;
    }
    serviceWarned_ = false;
    for (const auto& udid : present)
        if (!devices_.contains(udid)) handleAdded(udid);
    for (const auto& udid : devices_.keys())
        if (!present.contains(udid)) handleRemoved(udid);
}

void DeviceManager::handleAdded(const QString& udid) {
    if (devices_.contains(udid)) return;
    DeviceInfo info;
    info.udid = udid;
    info.connectedAt = QDateTime::currentDateTime();
    devices_.insert(udid, info);
    {
        QMutexLocker lock(&presentMutex_);
        present_.insert(udid);
    }
    PCM_INFO(kLog, "iPhone connected: {}", maskUdid(udid).toStdString());
    emit deviceAdded(udid);
    if (active_.isEmpty()) setActive(udid);
    refresh(udid);
}

void DeviceManager::handleRemoved(const QString& udid) {
    if (!devices_.remove(udid)) return;
    {
        QMutexLocker lock(&presentMutex_);
        present_.remove(udid);
    }
    pairing_.remove(udid);
    PCM_INFO(kLog, "iPhone disconnected: {}", maskUdid(udid).toStdString());
    emit deviceRemoved(udid);
    if (active_ == udid) {
        active_ = devices_.isEmpty() ? QString() : devices_.keys().first();
        emit activeChanged(active_);
    }
}

void DeviceManager::setActive(const QString& udid) {
    if (active_ == udid) return;
    active_ = udid;
    emit activeChanged(udid);
}

void DeviceManager::refresh(const QString& udid) {
    if (!devices_.contains(udid)) return;
    const DeviceInfo base = devices_.value(udid);
    QPointer<DeviceManager> self(this);
    pool_.start([self, udid, base, this] {
        DeviceInfo info = queryInfo(udid, false, base);
        QMetaObject::invokeMethod(
            this, [self, info] { if (self) self->apply(info); }, Qt::QueuedConnection);
    });
}

void DeviceManager::refreshBattery() {
    if (active_.isEmpty() || !devices_.contains(active_)) return;
    const DeviceInfo base = devices_.value(active_);
    if (base.pair != PairState::Paired) return;
    const QString udid = active_;
    QPointer<DeviceManager> self(this);
    pool_.start([self, udid, base, this] {
        DeviceInfo info = queryInfo(udid, true, base);
        QMetaObject::invokeMethod(
            this, [self, info] { if (self) self->apply(info); }, Qt::QueuedConnection);
    });
}

void DeviceManager::apply(const DeviceInfo& info) {
    if (!devices_.contains(info.udid)) return;  // unplugged meanwhile
    const bool wasReady = devices_.value(info.udid).pair == PairState::Paired &&
                          devices_.value(info.udid).infoLoaded;
    devices_[info.udid] = info;
    emit deviceUpdated(info.udid);
    const bool ready = info.pair == PairState::Paired && info.infoLoaded;
    if (ready && !wasReady) {
        PCM_INFO(kLog, "{} ({}, iOS {}) ready", info.marketingName.toStdString(),
                 info.productType.toStdString(), info.iosVersion.toStdString());
        emit deviceReady(info.udid);
    }
    const bool needsTrust = info.pair == PairState::NotPaired || info.pair == PairState::WaitingForTrust ||
                            info.pair == PairState::Locked;
    if (needsTrust && !pairing_.value(info.udid)) pair(info.udid);
}

DeviceInfo DeviceManager::queryInfo(const QString& udid, bool batteryOnly, const DeviceInfo& base) {
    DeviceInfo info = base;
    const QByteArray u = udid.toUtf8();
    idevice_t raw = nullptr;
    if (idevice_new_with_options(&raw, u.constData(), IDEVICE_LOOKUP_USBMUX) != IDEVICE_E_SUCCESS) {
        info.lastError = tr("Không mở được thiết bị qua usbmuxd");
        return info;
    }
    ios::Device dev(raw);

    lockdownd_client_t rawClient = nullptr;
    const lockdownd_error_t le = lockdownd_client_new_with_handshake(dev.get(), &rawClient, kLabel);
    ios::Lockdown client(rawClient);
    auto get = [&](const char* domain, const char* key) {
        ios::Plist p;
        lockdownd_get_value(client.get(), domain, key, p.out());
        return p;
    };

    if (le != LOCKDOWN_E_SUCCESS) {
        info.pair = pairStateFrom(le);
        info.lastError = QString::fromUtf8(ios::lockdownErrorText(le));
        PCM_DEBUG(kLog, "handshake {}: {}", maskUdid(udid).toStdString(), ios::lockdownErrorText(le));
        // Pre-pairing lockdown still answers a few public keys.
        lockdownd_client_t rawPublic = nullptr;
        if (lockdownd_client_new(dev.get(), &rawPublic, kLabel) == LOCKDOWN_E_SUCCESS) {
            client.reset(rawPublic);
            info.productType = qs(ios::plistString(get(nullptr, "ProductType").get()));
            info.iosVersion = qs(ios::plistString(get(nullptr, "ProductVersion").get()));
            info.deviceClass = qs(ios::plistString(get(nullptr, "DeviceClass").get()));
            info.marketingName = marketingName(info.productType);
            info.connector = connectorFor(info.productType);
        }
        return info;
    }

    info.pair = PairState::Paired;
    info.lastError.clear();
    if (!batteryOnly) {
        info.name = qs(ios::plistString(get(nullptr, "DeviceName").get()));
        info.productType = qs(ios::plistString(get(nullptr, "ProductType").get()));
        info.iosVersion = qs(ios::plistString(get(nullptr, "ProductVersion").get()));
        info.buildVersion = qs(ios::plistString(get(nullptr, "BuildVersion").get()));
        info.deviceClass = qs(ios::plistString(get(nullptr, "DeviceClass").get()));
        info.hardwareModel = qs(ios::plistString(get(nullptr, "HardwareModel").get()));
        info.marketingName = marketingName(info.productType);
        info.connector = connectorFor(info.productType);
        if (auto w = ios::plistNumber(get("com.apple.mobile.iTunes", "ScreenWidth").get()))
            info.screenWidth = static_cast<int>(*w);
        if (auto h = ios::plistNumber(get("com.apple.mobile.iTunes", "ScreenHeight").get()))
            info.screenHeight = static_cast<int>(*h);
        if (auto s = ios::plistNumber(get("com.apple.mobile.iTunes", "ScreenScaleFactor").get()))
            info.screenScale = *s;
        info.infoLoaded = true;
    }
    if (auto b = ios::plistUInt(get("com.apple.mobile.battery", "BatteryCurrentCapacity").get()))
        info.batteryPercent = static_cast<int>(*b);
    if (auto c = ios::plistBool(get("com.apple.mobile.battery", "BatteryIsCharging").get())) info.charging = *c;
    if (auto x = ios::plistBool(get("com.apple.mobile.battery", "ExternalConnected").get()))
        info.externalPower = *x;
    return info;
}

void DeviceManager::pair(const QString& udid) {
    if (!devices_.contains(udid) || pairing_.value(udid)) return;
    pairing_[udid] = true;
    QPointer<DeviceManager> self(this);
    pool_.start([self, udid, this] {
        pairBlocking(udid);
        QMetaObject::invokeMethod(
            this,
            [self, udid] {
                if (!self) return;
                self->pairing_.remove(udid);
                self->refresh(udid);
            },
            Qt::QueuedConnection);
    });
}

void DeviceManager::pairBlocking(const QString& udid) {
    const QByteArray u = udid.toUtf8();
    auto post = [this, udid](PairState s, const QString& err) {
        QPointer<DeviceManager> self(this);
        QMetaObject::invokeMethod(
            this,
            [self, udid, s, err] {
                if (!self || !self->devices_.contains(udid)) return;
                auto& d = self->devices_[udid];
                d.pair = s;
                d.lastError = err;
                emit self->deviceUpdated(udid);
            },
            Qt::QueuedConnection);
    };

    idevice_t raw = nullptr;
    if (idevice_new_with_options(&raw, u.constData(), IDEVICE_LOOKUP_USBMUX) != IDEVICE_E_SUCCESS) return;
    ios::Device dev(raw);
    lockdownd_client_t rawClient = nullptr;
    if (lockdownd_client_new(dev.get(), &rawClient, kLabel) != LOCKDOWN_E_SUCCESS) {
        post(PairState::Error, tr("Không kết nối được lockdownd"));
        return;
    }
    ios::Lockdown client(rawClient);
    if (lockdownd_validate_pair(client.get(), nullptr) == LOCKDOWN_E_SUCCESS) {
        post(PairState::Paired, {});
        return;
    }

    PCM_INFO(kLog, "requesting pairing with {}", maskUdid(udid).toStdString());
    // The user has up to 2 minutes to unlock and tap Trust.
    for (int attempt = 0; attempt < 120; ++attempt) {
        const lockdownd_error_t e = lockdownd_pair(client.get(), nullptr);
        if (e == LOCKDOWN_E_SUCCESS) {
            PCM_INFO(kLog, "paired with {}", maskUdid(udid).toStdString());
            post(PairState::Paired, {});
            return;
        }
        const PairState s = pairStateFrom(e);
        post(s, QString::fromUtf8(ios::lockdownErrorText(e)));
        if (s == PairState::Denied || s == PairState::Error) {
            PCM_WARN(kLog, "pairing stopped: {}", ios::lockdownErrorText(e));
            return;
        }
        QThread::msleep(1000);
        // Never block on the GUI thread here: the destructor waits for this pool.
        if (stopping_.load() || !isPresent(udid)) return;
    }
    post(PairState::NotPaired, tr("Hết thời gian chờ xác nhận Tin cậy"));
}

bool DeviceManager::isPresent(const QString& udid) const {
    QMutexLocker lock(&presentMutex_);
    return present_.contains(udid);
}

QString DeviceManager::maskUdid(const QString& udid) {
    if (udid.size() <= 12) return udid;
    return udid.left(8) + QStringLiteral("…") + udid.right(4);
}

}  // namespace pcm
