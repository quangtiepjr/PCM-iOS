#include "AppleSupport.h"

#include <QObject>
#include <QTcpSocket>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <libimobiledevice/libimobiledevice.h>

namespace pcm {

AppleSupportStatus checkAppleSupport() {
    AppleSupportStatus st;
#ifdef _WIN32
    if (SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT)) {
        if (SC_HANDLE svc = OpenServiceW(scm, L"Apple Mobile Device Service", SERVICE_QUERY_STATUS)) {
            st.serviceInstalled = true;
            SERVICE_STATUS ss{};
            if (QueryServiceStatus(svc, &ss)) st.serviceRunning = ss.dwCurrentState == SERVICE_RUNNING;
            CloseServiceHandle(svc);
        }
        CloseServiceHandle(scm);
    }
#else
    st.serviceInstalled = st.serviceRunning = true;  // usbmuxd daemon on Linux/macOS
#endif
    QTcpSocket sock;
    sock.connectToHost(QStringLiteral("127.0.0.1"), 27015);
    st.usbmuxReachable = sock.waitForConnected(400);
    sock.abort();
#ifndef _WIN32
    if (!st.usbmuxReachable) st.usbmuxReachable = true;  // unix socket, not TCP
#endif

    if (!st.serviceInstalled)
        st.detail = QObject::tr("Chưa cài Apple Mobile Device Support. Cài ứng dụng \"Apple Devices\" "
                                "(Microsoft Store) hoặc iTunes cho Windows.");
    else if (!st.serviceRunning)
        st.detail = QObject::tr("Dịch vụ Apple Mobile Device Service đang dừng. Mở services.msc, "
                                "đặt Startup type = Automatic rồi Start.");
    else if (!st.usbmuxReachable)
        st.detail = QObject::tr("Dịch vụ Apple đang chạy nhưng không mở cổng 27015 (usbmuxd). "
                                "Khởi động lại dịch vụ hoặc kiểm tra phần mềm diệt virus.");
    else
        st.detail = QObject::tr("Thành phần Apple sẵn sàng.");
    return st;
}

QString libimobiledeviceVersion() {
#ifdef PCM_HAVE_IMD_VERSION
    return QString::fromUtf8(libimobiledevice_version());
#else
    return QStringLiteral("1.3+");
#endif
}

}  // namespace pcm
