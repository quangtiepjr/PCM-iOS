// Wires the modules together: device detection -> streaming -> decoding ->
// rendering, input -> key mapping -> control backend, plus monitoring.
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVector>

#include <memory>

#include "AppSettings.h"
#include "control/ControlBackend.h"  // QPointer<ControlBackend> needs the complete type
#include "core/ClockSync.h"
#include "core/ControlTypes.h"
#include "core/FrameQueue.h"
#include "core/PcmProtocol.h"
#include "mapping/KeyMapStore.h"

namespace pcm {

class DecodeWorker;
class DeviceManager;
class InputRouter;
class PerfMonitor;
class StreamSession;
class VideoWidget;

class AppController : public QObject {
    Q_OBJECT
public:
    explicit AppController(QObject* parent = nullptr);
    ~AppController() override;

    void attachVideo(VideoWidget* video);

    AppSettings& settings() { return settings_; }
    void applySettings();  // persist + push to every module

    DeviceManager* devices() const { return devices_; }
    StreamSession* session() const { return session_; }
    InputRouter* input() const { return input_; }
    PerfMonitor* perf() const { return perf_; }
    KeyMapStore& keymaps() { return keymaps_; }
    ControlBackend* backend() const { return backend_; }
    VideoWidget* video() const { return video_; }
    bool mirroring() const { return mirroring_; }
    bool gamingMode() const { return settings_.gamingMode; }
    proto::Hello hello() const { return hello_; }

public slots:
    void startMirroring();
    void stopMirroring();
    void toggleMirroring();
    void setGamingMode(bool on);
    void setMappingEnabled(bool on);
    void activateProfile(const QString& name);
    void reloadActiveProfile();
    void rotate();
    void screenshot();
    void sendText(const QString& text);
    void systemAction(pcm::control::SystemAction a);
    void restartBackend();
    void setMouseLock(bool on);
    void runLatencyTest();
    void startCalibration();
    void setOverlayKeys(bool on);       // key hints over the video
    void setOverlayOpacity(int percent);
    void refreshOverlay();

signals:
    void mirroringChanged(bool on);
    void streamStateChanged(const QString& text, bool streaming);
    void notify(const QString& title, const QString& message);
    void backendStatus(const QString& text, bool ready);
    void gamingModeChanged(bool on);
    void mappingChanged(bool enabled, const QString& profile);
    void latencyTestProgress(const QString& text);
    void latencyTestFinished(const QString& summary);
    void screenshotSaved(const QString& path);
    void calibrationResult(double countsPerPoint);
    void overlayKeysChanged(bool on);

private:
    proto::StreamConfig streamConfig() const;
    void createBackend();
    void onDeviceReady(const QString& udid);
    void onDeviceRemoved(const QString& udid);
    void pollGeometry();
    void latencyStep();

    AppSettings settings_;
    std::unique_ptr<video::FrameQueue> queue_;
    std::shared_ptr<sync::ClockSync> clock_;
    DeviceManager* devices_ = nullptr;
    StreamSession* session_ = nullptr;
    std::unique_ptr<DecodeWorker> decoder_;
    InputRouter* input_ = nullptr;
    PerfMonitor* perf_ = nullptr;
    KeyMapStore keymaps_;
    QPointer<ControlBackend> backend_;
    VideoWidget* video_ = nullptr;

    bool mirroring_ = false;
    bool streamingAnnounced_ = false;
    QString mirrorUdid_;
    int userRotation_ = 0;
    proto::Hello hello_;
    QTimer geometryTimer_;
    int lastDispW_ = 0, lastDispH_ = 0;
    proto::StreamConfig lastStreamConfig_;
    bool streamConfigSent_ = false;

    struct LatencyTest {
        bool running = false;
        int remaining = 0;
        int phase = 0;
        qint64 phaseStartMs = 0;
        QVector<double> samples;
        QTimer timer;
    } lt_;
};

}  // namespace pcm
