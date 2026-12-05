// Checks for the Apple components Windows needs before libimobiledevice can
// see an iPhone (docs/COMPONENTS.md).
#pragma once

#include <QString>

namespace pcm {

struct AppleSupportStatus {
    bool serviceInstalled = false;   // "Apple Mobile Device Service" registered
    bool serviceRunning = false;
    bool usbmuxReachable = false;    // 127.0.0.1:27015 accepts connections
    QString detail;
    bool ok() const { return serviceRunning && usbmuxReachable; }
};

AppleSupportStatus checkAppleSupport();
QString libimobiledeviceVersion();

}  // namespace pcm
