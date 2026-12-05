// Minimal overlapped Win32 serial port. Overlapped I/O matters: with a
// synchronous handle Windows serialises ReadFile and WriteFile, so a pending
// read would delay every mouse report.
#pragma once

#include <QList>
#include <QString>

#include <cstdint>
#include <vector>

namespace pcm {

struct SerialPortInfo {
    QString port;          // "COM7"
    QString description;   // friendly name
    QString hardwareId;    // "USB\\VID_303A&PID_1001..."
    bool likelyBridge = false;  // Espressif / Nordic / Seeed USB VID
};

class SerialPort {
public:
    SerialPort() = default;
    ~SerialPort();
    SerialPort(const SerialPort&) = delete;
    SerialPort& operator=(const SerialPort&) = delete;

    static QList<SerialPortInfo> enumerate();

    bool open(const QString& port, uint32_t baud, QString* error);
    void close();
    bool isOpen() const;
    bool write(const uint8_t* data, size_t size);
    // Returns bytes read (0 on timeout, -1 on error).
    int read(uint8_t* buf, size_t cap, int timeoutMs);

private:
    void* handle_ = nullptr;     // HANDLE
    void* readEvent_ = nullptr;  // HANDLE
    void* writeEvent_ = nullptr; // HANDLE
};

}  // namespace pcm
