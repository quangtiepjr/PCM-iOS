// Byte-stream transports used by the Video Streaming Module and WDA backend.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace pcm {

class ITransport {
public:
    virtual ~ITransport() = default;
    virtual bool open(std::string* error) = 0;
    virtual void close() = 0;
    // > 0: bytes read; 0: timeout; < 0: connection closed or failed.
    virtual int read(uint8_t* buf, size_t cap, int timeoutMs) = 0;
    virtual bool writeAll(const uint8_t* data, size_t size) = 0;
    virtual std::string describe() const = 0;
};

// TCP tunnel to a port on the iPhone through usbmuxd (Apple Mobile Device
// Service on Windows). This is how the PC reaches the companion's listener
// over the USB cable — no Wi-Fi involved.
std::unique_ptr<ITransport> makeUsbmuxTransport(const std::string& udid, uint16_t devicePort);

// Plain TCP, for the developer fake-device simulator (tools/fake_device.py).
std::unique_ptr<ITransport> makeTcpTransport(const std::string& host, uint16_t port);

}  // namespace pcm
