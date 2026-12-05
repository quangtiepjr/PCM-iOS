#include <libimobiledevice/libimobiledevice.h>

#include <algorithm>

#include "Transport.h"
#include "core/Log.h"

namespace pcm {
namespace {

class UsbmuxTransport final : public ITransport {
public:
    UsbmuxTransport(std::string udid, uint16_t port) : udid_(std::move(udid)), port_(port) {}
    ~UsbmuxTransport() override { close(); }

    bool open(std::string* error) override {
        close();
        if (idevice_new_with_options(&device_, udid_.c_str(), IDEVICE_LOOKUP_USBMUX) != IDEVICE_E_SUCCESS) {
            if (error) *error = "iPhone not found on usbmuxd";
            device_ = nullptr;
            return false;
        }
        const idevice_error_t e = idevice_connect(device_, port_, &conn_);
        if (e != IDEVICE_E_SUCCESS) {
            // Typically "connection refused": nothing listens on the port, i.e.
            // the PCM broadcast has not been started on the iPhone yet.
            if (error) *error = "device port " + std::to_string(port_) + " refused (" + std::to_string(e) + ")";
            conn_ = nullptr;
            idevice_free(device_);
            device_ = nullptr;
            return false;
        }
        return true;
    }

    void close() override {
        if (conn_) {
            idevice_disconnect(conn_);
            conn_ = nullptr;
        }
        if (device_) {
            idevice_free(device_);
            device_ = nullptr;
        }
    }

    int read(uint8_t* buf, size_t cap, int timeoutMs) override {
        if (!conn_) return -1;
        uint32_t got = 0;
        const idevice_error_t e = idevice_connection_receive_timeout(
            conn_, reinterpret_cast<char*>(buf), static_cast<uint32_t>(cap), &got, static_cast<unsigned>(timeoutMs));
        if (got > 0) return static_cast<int>(got);  // SUCCESS or NOT_ENOUGH_DATA with data
        if (e == IDEVICE_E_TIMEOUT || e == IDEVICE_E_SUCCESS) return 0;
        return -1;  // peer closed (usbmux reports it as an error) or cable pulled
    }

    bool writeAll(const uint8_t* data, size_t size) override {
        if (!conn_) return false;
        size_t off = 0;
        while (off < size) {
            uint32_t sent = 0;
            const uint32_t chunk = static_cast<uint32_t>(std::min<size_t>(size - off, 1u << 20));
            if (idevice_connection_send(conn_, reinterpret_cast<const char*>(data + off), chunk, &sent) !=
                    IDEVICE_E_SUCCESS ||
                sent == 0)
                return false;
            off += sent;
        }
        return true;
    }

    std::string describe() const override { return "usbmux:" + udid_.substr(0, 8) + ":" + std::to_string(port_); }

private:
    std::string udid_;
    uint16_t port_;
    idevice_t device_ = nullptr;
    idevice_connection_t conn_ = nullptr;
};

}  // namespace

std::unique_ptr<ITransport> makeUsbmuxTransport(const std::string& udid, uint16_t devicePort) {
    return std::make_unique<UsbmuxTransport>(udid, devicePort);
}

}  // namespace pcm
