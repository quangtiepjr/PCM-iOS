#include "SerialPort.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// clang-format off
#include <devguid.h>
#include <initguid.h>
#include <ntddser.h>
#include <setupapi.h>
// clang-format on

namespace pcm {

namespace {
HANDLE h(void* p) { return static_cast<HANDLE>(p); }

QString regString(HDEVINFO set, SP_DEVINFO_DATA& data, DWORD prop) {
    wchar_t buf[512] = {};
    DWORD type = 0;
    if (SetupDiGetDeviceRegistryPropertyW(set, &data, prop, &type, reinterpret_cast<PBYTE>(buf), sizeof(buf) - 2,
                                          nullptr))
        return QString::fromWCharArray(buf);
    return {};
}
}  // namespace

QList<SerialPortInfo> SerialPort::enumerate() {
    QList<SerialPortInfo> out;
    HDEVINFO set = SetupDiGetClassDevsW(&GUID_DEVINTERFACE_COMPORT, nullptr, nullptr,
                                        DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return out;
    SP_DEVINFO_DATA data{};
    data.cbSize = sizeof(data);
    for (DWORD i = 0; SetupDiEnumDeviceInfo(set, i, &data); ++i) {
        HKEY key = SetupDiOpenDevRegKey(set, &data, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
        if (key == INVALID_HANDLE_VALUE) continue;
        wchar_t name[64] = {};
        DWORD size = sizeof(name) - 2;
        DWORD type = 0;
        const bool ok = RegQueryValueExW(key, L"PortName", nullptr, &type, reinterpret_cast<LPBYTE>(name), &size) ==
                        ERROR_SUCCESS;
        RegCloseKey(key);
        if (!ok) continue;
        SerialPortInfo info;
        info.port = QString::fromWCharArray(name);
        info.description = regString(set, data, SPDRP_FRIENDLYNAME);
        info.hardwareId = regString(set, data, SPDRP_HARDWAREID);
        const QString hw = info.hardwareId.toUpper();
        // 303A Espressif, 1915 Nordic, 2886 Seeed, 239A Adafruit
        info.likelyBridge = hw.contains("VID_303A") || hw.contains("VID_1915") || hw.contains("VID_2886") ||
                            hw.contains("VID_239A");
        out.append(info);
    }
    SetupDiDestroyDeviceInfoList(set);
    return out;
}

SerialPort::~SerialPort() { close(); }

bool SerialPort::isOpen() const { return handle_ != nullptr; }

bool SerialPort::open(const QString& port, uint32_t baud, QString* error) {
    close();
    const std::wstring path = (QStringLiteral("\\\\.\\") + port).toStdWString();
    HANDLE hp = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                            FILE_FLAG_OVERLAPPED, nullptr);
    if (hp == INVALID_HANDLE_VALUE) {
        if (error) *error = QStringLiteral("Không mở được %1 (mã %2)").arg(port).arg(GetLastError());
        return false;
    }
    DCB dcb{};
    dcb.DCBlength = sizeof(dcb);
    GetCommState(hp, &dcb);
    dcb.BaudRate = baud;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;  // ESP32-S3 USB-CDC needs DTR to start sending
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutX = dcb.fInX = FALSE;
    SetCommState(hp, &dcb);
    COMMTIMEOUTS to{};
    to.ReadIntervalTimeout = MAXDWORD;          // return as soon as any byte arrives...
    to.ReadTotalTimeoutMultiplier = MAXDWORD;
    to.ReadTotalTimeoutConstant = 100;           // ...or after 100 ms
    to.WriteTotalTimeoutConstant = 200;
    SetCommTimeouts(hp, &to);
    PurgeComm(hp, PURGE_RXCLEAR | PURGE_TXCLEAR);
    handle_ = hp;
    readEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    writeEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    return true;
}

void SerialPort::close() {
    if (handle_) {
        CancelIoEx(h(handle_), nullptr);
        CloseHandle(h(handle_));
        handle_ = nullptr;
    }
    if (readEvent_) {
        CloseHandle(h(readEvent_));
        readEvent_ = nullptr;
    }
    if (writeEvent_) {
        CloseHandle(h(writeEvent_));
        writeEvent_ = nullptr;
    }
}

bool SerialPort::write(const uint8_t* data, size_t size) {
    if (!handle_) return false;
    OVERLAPPED ov{};
    ov.hEvent = h(writeEvent_);
    ResetEvent(ov.hEvent);
    DWORD written = 0;
    if (!WriteFile(h(handle_), data, static_cast<DWORD>(size), &written, &ov)) {
        if (GetLastError() != ERROR_IO_PENDING) return false;
        if (WaitForSingleObject(ov.hEvent, 500) != WAIT_OBJECT_0) {
            CancelIoEx(h(handle_), &ov);
            GetOverlappedResult(h(handle_), &ov, &written, TRUE);
            return false;
        }
        if (!GetOverlappedResult(h(handle_), &ov, &written, FALSE)) return false;
    }
    return written == size;
}

int SerialPort::read(uint8_t* buf, size_t cap, int timeoutMs) {
    if (!handle_) return -1;
    OVERLAPPED ov{};
    ov.hEvent = h(readEvent_);
    ResetEvent(ov.hEvent);
    DWORD got = 0;
    if (!ReadFile(h(handle_), buf, static_cast<DWORD>(cap), &got, &ov)) {
        if (GetLastError() != ERROR_IO_PENDING) return -1;
        const DWORD w = WaitForSingleObject(ov.hEvent, static_cast<DWORD>(timeoutMs));
        if (w != WAIT_OBJECT_0) {
            CancelIoEx(h(handle_), &ov);
            GetOverlappedResult(h(handle_), &ov, &got, TRUE);
            return static_cast<int>(got);
        }
        if (!GetOverlappedResult(h(handle_), &ov, &got, FALSE)) return -1;
    }
    return static_cast<int>(got);
}

}  // namespace pcm
