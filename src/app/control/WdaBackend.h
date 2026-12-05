// WebDriverAgent backend: XCUITest-driven touch synthesis through the same
// usbmux tunnel (device port 8100). Gives true multi-touch and Unicode text
// entry, but every gesture is executed as a whole after the fingers lift, so
// it suits UI automation and taps — not continuous game control.
#pragma once

#include <QHash>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QVector>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "ControlBackend.h"

namespace pcm {

class ITransport;

class WdaBackend final : public ControlBackend {
    Q_OBJECT
public:
    explicit WdaBackend(QObject* parent = nullptr);
    ~WdaBackend() override;

    QString id() const override { return QStringLiteral("wda"); }
    QString displayName() const override { return tr("WebDriverAgent (Developer Mode)"); }
    control::Capabilities capabilities() const override;
    bool start() override;
    void stop() override;

    void setDevice(const QString& udid) { udid_ = udid; }
    void setPort(int port) { port_ = port; }

    void setScreenGeometry(double widthPt, double heightPt) override;
    void touch(const control::TouchCmd& cmd) override;
    void scroll(control::NormPoint at, int vSteps, int hSteps) override;
    void key(uint8_t hidUsage, bool down) override;
    bool typeText(const QString& text) override;
    void systemAction(control::SystemAction a) override;
    void releaseAll() override;

private:
    struct Sample {
        qint64 tMs;
        double x, y;  // points
    };
    struct HttpResult {
        int status = 0;
        std::string body;
    };

    void post(std::function<void()> job);
    void workerLoop();
    bool ensureSession();
    HttpResult http(const char* method, const std::string& path, const std::string& body);
    bool httpOnce(const char* method, const std::string& path, const std::string& body, HttpResult& out);
    void performGesture(QHash<int, QVector<Sample>> fingers);
    void flushTyped();

    QString udid_;
    int port_ = 8100;
    std::unique_ptr<ITransport> conn_;  // worker thread only
    std::string session_;               // worker thread only
    std::atomic<double> widthPt_{393}, heightPt_{852};

    std::thread worker_;
    std::atomic<bool> running_{false};
    std::mutex qm_;
    std::condition_variable qcv_;
    std::deque<std::function<void()>> jobs_;

    QHash<int, QVector<Sample>> fingers_;  // GUI thread
    QSet<int> lifted_;
    QString typed_;
    QTimer typeTimer_;
    bool shift_ = false;
};

}  // namespace pcm
