// EXPERIMENTAL: the PC's own Bluetooth adapter as a BLE HID-over-GATT
// peripheral. Requirements and caveats (docs/INPUT_GUIDE.md §2.2):
//  * adapter + driver must support the LE peripheral role;
//  * Windows publishes the Device Information service itself;
//  * the iPhone must pair from Settings > Bluetooth; Windows shows the PIN.
// Whether a given adapter/iOS combination accepts the HID service has to be
// verified in the field — the ESP32 bridge is the dependable option.
#include "BleHidPeripheral.h"

#include <algorithm>
#include <chrono>
#include <iterator>
#include <stdexcept>

#include <winrt/base.h>
#include <winrt/Windows.Devices.Bluetooth.GenericAttributeProfile.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Storage.Streams.h>

#include "core/HidDescriptor.h"
#include "core/Log.h"

namespace pcm {

namespace bt = winrt::Windows::Devices::Bluetooth;
namespace gatt = winrt::Windows::Devices::Bluetooth::GenericAttributeProfile;
namespace ss = winrt::Windows::Storage::Streams;

namespace {
constexpr const char* kLog = "win-ble";

ss::IBuffer toBuffer(const std::vector<uint8_t>& v) {
    ss::DataWriter w;
    w.WriteBytes(winrt::array_view<const uint8_t>(v.data(), v.data() + v.size()));
    return w.DetachBuffer();
}

winrt::guid uuid16(uint16_t id) { return bt::BluetoothUuidHelper::FromShortId(id); }
}  // namespace

struct BleHidPeripheral::Impl {
    gatt::GattServiceProvider provider{nullptr};
    gatt::GattLocalCharacteristic keyboard{nullptr};
    gatt::GattLocalCharacteristic mouse{nullptr};
    gatt::GattLocalCharacteristic consumer{nullptr};
    std::vector<gatt::GattLocalCharacteristic> keepAlive;
    std::atomic<int> subscribers{0};

    // Link tuning (Windows 11+): ask the iPhone for the shortest connection
    // interval. The request holds only while these objects are alive.
    bt::BluetoothLEDevice linkDevice{nullptr};
    bt::BluetoothLEPreferredConnectionParametersRequest linkRequest{nullptr};
    winrt::event_token linkToken{};

    void logLinkParams(const char* when) {
        try {
            const auto p = linkDevice.GetConnectionParameters();
            PCM_INFO(kLog, "BLE connection {}: interval {:.2f} ms, peripheral latency {}, timeout {} ms", when,
                     p.ConnectionInterval() * 1.25, p.ConnectionLatency(), p.LinkTimeout() * 10);
        } catch (...) {
        }
    }

    void tuneLink() {
        namespace meta = winrt::Windows::Foundation::Metadata;
        try {
            auto clients = mouse.SubscribedClients();
            if (clients.Size() == 0) return;
            if (!meta::ApiInformation::IsMethodPresent(L"Windows.Devices.Bluetooth.BluetoothLEDevice",
                                                       L"RequestPreferredConnectionParameters")) {
                PCM_INFO(kLog, "link tuning needs Windows 11; keeping the iPhone's default connection interval");
                return;
            }
            linkDevice = bt::BluetoothLEDevice::FromIdAsync(clients.GetAt(0).Session().DeviceId().Id()).get();
            if (!linkDevice) {
                PCM_WARN(kLog, "link tuning: no device object for the iPhone");
                return;
            }
            logLinkParams("before tuning");
            linkToken = linkDevice.ConnectionParametersChanged(
                [this](bt::BluetoothLEDevice const&, winrt::Windows::Foundation::IInspectable const&) {
                    logLinkParams("changed");
                });
            linkRequest = linkDevice.RequestPreferredConnectionParameters(
                bt::BluetoothLEPreferredConnectionParameters::ThroughputOptimized());
            PCM_INFO(kLog, "link tuning: requested ThroughputOptimized (status {})",
                     static_cast<int>(linkRequest.Status()));
        } catch (const winrt::hresult_error& e) {
            PCM_WARN(kLog, "link tuning failed: {}", winrt::to_string(e.message()));
        }
    }

    void releaseLink() {
        try {
            if (linkDevice && linkToken.value) linkDevice.ConnectionParametersChanged(linkToken);
            if (linkRequest) linkRequest.Close();
        } catch (...) {
        }
        linkToken = {};
        linkRequest = nullptr;
        linkDevice = nullptr;
    }

    gatt::GattLocalCharacteristic make(uint16_t uuid, gatt::GattCharacteristicProperties props,
                                       const std::vector<uint8_t>& value) {
        gatt::GattLocalCharacteristicParameters p;
        p.CharacteristicProperties(props);
        p.ReadProtectionLevel(gatt::GattProtectionLevel::EncryptionRequired);
        p.WriteProtectionLevel(gatt::GattProtectionLevel::EncryptionRequired);
        if (!value.empty()) p.StaticValue(toBuffer(value));
        auto r = provider.Service().CreateCharacteristicAsync(uuid16(uuid), p).get();
        if (r.Error() != bt::BluetoothError::Success)
            throw std::runtime_error("CreateCharacteristic 0x" + std::to_string(uuid) + " failed");
        auto c = r.Characteristic();
        if ((props & gatt::GattCharacteristicProperties::WriteWithoutResponse) ==
                gatt::GattCharacteristicProperties::WriteWithoutResponse ||
            (props & gatt::GattCharacteristicProperties::Write) == gatt::GattCharacteristicProperties::Write) {
            c.WriteRequested([](gatt::GattLocalCharacteristic const&, gatt::GattWriteRequestedEventArgs const& args) {
                auto deferral = args.GetDeferral();
                auto req = args.GetRequestAsync().get();
                if (req && req.Option() == gatt::GattWriteOption::WriteWithResponse) req.Respond();
                deferral.Complete();
            });
        }
        keepAlive.push_back(c);
        return c;
    }

    void reportReference(gatt::GattLocalCharacteristic const& c, uint8_t id, uint8_t type) {
        gatt::GattLocalDescriptorParameters d;
        d.ReadProtectionLevel(gatt::GattProtectionLevel::EncryptionRequired);
        d.StaticValue(toBuffer({id, type}));
        auto r = c.CreateDescriptorAsync(uuid16(0x2908), d).get();
        if (r.Error() != bt::BluetoothError::Success) throw std::runtime_error("Report Reference descriptor failed");
    }
};

BleHidPeripheral::BleHidPeripheral() = default;
BleHidPeripheral::~BleHidPeripheral() { stop(); }

void BleHidPeripheral::report(Status s, const std::string& detail) {
    if (statusCb_) statusCb_(s, detail);
}

void BleHidPeripheral::start() {
    stop();
    running_ = true;
    thread_ = std::thread([this] { run(); });
}

void BleHidPeripheral::stop() {
    running_ = false;
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void BleHidPeripheral::sendReport(uint8_t reportId, std::vector<uint8_t> data) {
    if (!running_) return;
    {
        std::lock_guard<std::mutex> lk(m_);
        if (queue_.size() > 2048) queue_.pop_front();
        queue_.emplace_back(reportId, std::move(data));
    }
    cv_.notify_one();
}

int BleHidPeripheral::backlog() const {
    std::lock_guard<std::mutex> lk(m_);
    return static_cast<int>(queue_.size()) + inFlight_.load();
}

void BleHidPeripheral::run() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    impl_ = std::make_unique<Impl>();
    using P = gatt::GattCharacteristicProperties;
    try {
        auto adapter = bt::BluetoothAdapter::GetDefaultAsync().get();
        if (!adapter) throw std::runtime_error("Máy tính không có Bluetooth");
        if (!adapter.IsLowEnergySupported() || !adapter.IsPeripheralRoleSupported())
            throw std::runtime_error("Adapter Bluetooth không hỗ trợ vai trò LE peripheral");

        auto res = gatt::GattServiceProvider::CreateAsync(uuid16(0x1812)).get();
        if (res.Error() != bt::BluetoothError::Success)
            throw std::runtime_error("Windows từ chối tạo dịch vụ HID (BluetoothError " +
                                     std::to_string(static_cast<int>(res.Error())) + ")");
        impl_->provider = res.ServiceProvider();

        const std::vector<uint8_t> reportMap(std::begin(hid::kReportMap), std::end(hid::kReportMap));
        impl_->make(0x2A4A, P::Read, {0x11, 0x01, 0x00, 0x02});            // HID Information 1.11, normally connectable
        impl_->make(0x2A4B, P::Read, reportMap);                           // Report Map
        impl_->make(0x2A4C, P::WriteWithoutResponse, {});                  // HID Control Point
        impl_->make(0x2A4E, P::Read | P::WriteWithoutResponse, {0x01});    // Protocol Mode = Report
        impl_->keyboard = impl_->make(0x2A4D, P::Read | P::Notify, std::vector<uint8_t>(8, 0));
        impl_->reportReference(impl_->keyboard, hid::kReportIdKeyboard, 0x01);
        auto leds = impl_->make(0x2A4D, P::Read | P::Write | P::WriteWithoutResponse, {0x00});
        impl_->reportReference(leds, hid::kReportIdKeyboard, 0x02);
        impl_->mouse = impl_->make(0x2A4D, P::Read | P::Notify, std::vector<uint8_t>(7, 0));
        impl_->reportReference(impl_->mouse, hid::kReportIdMouse, 0x01);
        impl_->consumer = impl_->make(0x2A4D, P::Read | P::Notify, std::vector<uint8_t>(2, 0));
        impl_->reportReference(impl_->consumer, hid::kReportIdConsumer, 0x01);

        auto onSubs = [this](gatt::GattLocalCharacteristic const& c, winrt::Windows::Foundation::IInspectable const&) {
            const int n = static_cast<int>(c.SubscribedClients().Size());
            const int before = impl_->subscribers.exchange(n);
            if (n > 0 && before == 0) report(Status::Connected, "iPhone đã đăng ký nhận báo cáo HID");
            if (n == 0 && before > 0) report(Status::Advertising, "iPhone ngắt kết nối");
        };
        impl_->mouse.SubscribedClientsChanged(onSubs);

        gatt::GattServiceProviderAdvertisingParameters ap;
        ap.IsConnectable(true);
        ap.IsDiscoverable(true);
        impl_->provider.AdvertisementStatusChanged(
            [this](gatt::GattServiceProvider const&, gatt::GattServiceProviderAdvertisementStatusChangedEventArgs const& a) {
                if (a.Status() == gatt::GattServiceProviderAdvertisementStatus::Aborted)
                    report(Status::Failed, "Quảng bá Bluetooth bị hủy (lỗi " +
                                               std::to_string(static_cast<int>(a.Error())) + ")");
            });
        impl_->provider.StartAdvertising(ap);
        report(Status::Advertising, "Đang quảng bá dịch vụ HID — ghép nối từ iPhone trong Cài đặt > Bluetooth");
        PCM_INFO(kLog, "HID-over-GATT service advertising");
    } catch (const winrt::hresult_error& e) {
        const std::string msg = winrt::to_string(e.message());
        PCM_ERROR(kLog, "WinRT error: {}", msg);
        report(Status::Failed, msg);
        impl_.reset();
        winrt::uninit_apartment();
        return;
    } catch (const std::exception& e) {
        PCM_ERROR(kLog, "{}", e.what());
        report(Status::Failed, e.what());
        impl_.reset();
        winrt::uninit_apartment();
        return;
    }

    // Throughput log: how many reports per second the link really carries.
    using Clock = std::chrono::steady_clock;
    auto windowStart = Clock::now();
    int sentInWindow = 0;
    size_t maxQueued = 0;
    double notifyMsSum = 0;
    bool linkTuned = false;
    while (running_) {
        // Once the iPhone subscribes, ask for the shortest connection interval:
        // it bounds both input latency and how many reports per second fit.
        const bool subscribed = impl_->subscribers.load() > 0;
        if (subscribed && !linkTuned) {
            linkTuned = true;
            impl_->tuneLink();
        } else if (!subscribed && linkTuned) {
            linkTuned = false;
            impl_->releaseLink();
        }
        std::pair<uint8_t, std::vector<uint8_t>> item;
        {
            std::unique_lock<std::mutex> lk(m_);
            cv_.wait_for(lk, std::chrono::milliseconds(200), [&] { return !running_ || !queue_.empty(); });
            const auto now = Clock::now();
            if (now - windowStart >= std::chrono::seconds(5)) {
                if (sentInWindow > 0)
                    PCM_INFO(kLog, "HID link: {:.1f} reports/s, notify {:.1f} ms avg, max queue {}",
                             sentInWindow / std::chrono::duration<double>(now - windowStart).count(),
                             notifyMsSum / sentInWindow, maxQueued);
                windowStart = now;
                sentInWindow = 0;
                maxQueued = 0;
                notifyMsSum = 0;
            }
            if (queue_.empty()) continue;
            maxQueued = (std::max)(maxQueued, queue_.size());
            item = std::move(queue_.front());
            queue_.pop_front();
            inFlight_ = 1;
        }
        struct InFlightReset {
            std::atomic<int>& v;
            ~InFlightReset() { v = 0; }
        } inFlightReset{inFlight_};
        if (impl_->subscribers.load() == 0) continue;
        gatt::GattLocalCharacteristic target{nullptr};
        if (item.first == hid::kReportIdKeyboard) target = impl_->keyboard;
        else if (item.first == hid::kReportIdMouse) target = impl_->mouse;
        else target = impl_->consumer;
        try {
            // Waiting keeps reports in order and paces us to the connection interval.
            const auto t0 = Clock::now();
            target.NotifyValueAsync(toBuffer(item.second)).get();
            notifyMsSum += std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
            ++sentInWindow;
        } catch (const winrt::hresult_error& e) {
            PCM_WARN(kLog, "notify failed: {}", winrt::to_string(e.message()));
        }
    }
    impl_->releaseLink();
    try {
        if (impl_->provider) impl_->provider.StopAdvertising();
    } catch (...) {
    }
    impl_.reset();
    report(Status::Stopped, {});
    winrt::uninit_apartment();
}

}  // namespace pcm
