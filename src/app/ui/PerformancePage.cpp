#include <QGridLayout>

#include "AppController.h"
#include "Pages.h"
#include "Widgets.h"

namespace pcm::ui {

PerformancePage::PerformancePage(AppController* c, QWidget* parent) : QWidget(parent), c_(c) {
    auto* content = new QWidget;
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(28, 24, 28, 24);
    root->setSpacing(14);
    root->addWidget(pageTitle(tr("Hiệu suất")));
    root->addWidget(mutedLabel(tr("Số liệu đo trực tiếp, cập nhật 2 lần/giây. Độ trễ hình = từ lúc iPhone chụp khung "
                                  "đến lúc PC trình chiếu, tính bằng đồng bộ đồng hồ kiểu NTP qua cáp.")));

    auto* grid = new QGridLayout;
    grid->setSpacing(12);
    fps_ = new MetricTile(tr("Khung hình / giây"), "FPS");
    bitrate_ = new MetricTile(tr("Bitrate"), "Mb/s");
    glass_ = new MetricTile(tr("Độ trễ hình (chụp → hiển thị)"), "ms");
    decode_ = new MetricTile(tr("Thời gian giải mã"), "ms");
    render_ = new MetricTile(tr("Thời gian render"), "ms");
    rtt_ = new MetricTile(tr("Khứ hồi USB (RTT)"), "ms");
    input_ = new MetricTile(tr("Độ trễ điều khiển ước tính"), "ms");
    cpu_ = new MetricTile(tr("CPU của easyMirror"), "%");
    ram_ = new MetricTile(tr("Bộ nhớ"), "MB");
    const QList<MetricTile*> tiles{fps_, bitrate_, glass_, decode_, render_, rtt_, input_, cpu_, ram_};
    for (int i = 0; i < tiles.size(); ++i) grid->addWidget(tiles[i], i / 3, i % 3);
    root->addLayout(grid);

    QVBoxLayout* b = nullptr;
    auto* pipe = makeCard(tr("Đường ống"), &b);
    pipeline_ = new QLabel;
    pipeline_->setWordWrap(true);
    counters_ = mutedLabel({});
    b->addWidget(pipeline_);
    b->addWidget(counters_);
    root->addWidget(pipe);

    auto* lat = makeCard(tr("Đo độ trễ chạm → hình thực tế"), &b);
    b->addWidget(mutedLabel(tr(
        "Trên iPhone mở easyMirror → \"Đo độ trễ\" (màn hình đen, chuyển trắng khi được chạm). easyMirror chạm vào giữa "
        "màn hình qua backend điều khiển và đo thời gian tới khi khung hình trắng được giải mã trên PC. 10 mẫu.")));
    latencyBtn_ = new QPushButton(tr("Bắt đầu đo"));
    latencyBtn_->setObjectName("primary");
    b->addWidget(latencyBtn_, 0, Qt::AlignLeft);
    latencyResult_ = new QLabel;
    latencyResult_->setWordWrap(true);
    latencyResult_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    b->addWidget(latencyResult_);
    root->addWidget(lat);
    root->addStretch();

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(makePage(content));

    connect(c_->perf(), &PerfMonitor::updated, this, &PerformancePage::update);
    connect(latencyBtn_, &QPushButton::clicked, this, [this] {
        latencyBtn_->setEnabled(false);
        latencyResult_->setText(tr("Đang đo…"));
        c_->runLatencyTest();
    });
    connect(c_, &AppController::latencyTestProgress, latencyResult_, &QLabel::setText);
    connect(c_, &AppController::latencyTestFinished, this, [this](const QString& s) {
        latencyBtn_->setEnabled(true);
        latencyResult_->setText(s);
    });
    connect(c_->perf(), &PerfMonitor::qualityChanged, this,
            [this](int, const QString& why) { counters_->setText(why); });
}

void PerformancePage::update(const PerfSnapshot& s) {
    fps_->setValue(s.presentFps, 0,
                   tr("nhận %1 • giải mã %2").arg(s.recvFps, 0, 'f', 0).arg(s.decodeFps, 0, 'f', 0));
    bitrate_->setValue(s.bitrateMbps, 1);
    if (s.clockValid) glass_->setValue(s.glassMs, 1, tr("p95 %1 ms").arg(s.glassP95, 0, 'f', 1));
    else glass_->setText(tr("—"), tr("chờ đồng bộ đồng hồ"));
    decode_->setValue(s.decodeMs, 2, tr("p95 %1 ms • chờ hàng đợi %2 ms").arg(s.decodeP95, 0, 'f', 2).arg(s.networkToDecodeMs, 0, 'f', 1));
    render_->setValue(s.renderMs, 2, tr("giải mã → hiển thị %1 ms").arg(s.decodeToPresentMs, 0, 'f', 1));
    rtt_->setValue(s.rttMs, 2);
    input_->setValue(s.inputLatencyMs, 1, tr("ước tính, chưa gồm phản hồi của app"));
    cpu_->setValue(s.cpuPercent, 1);
    ram_->setValue(s.ramMB, 0);
    pipeline_->setText(tr("Giải mã: %1  •  Hình: %2×%3  •  Trình chiếu: %4  •  Mức chất lượng tự động: %5")
                           .arg(s.decoder.isEmpty() ? tr("chưa mở") : s.decoder)
                           .arg(s.videoWidth)
                           .arg(s.videoHeight)
                           .arg(s.tearing ? tr("không chờ VSync (Gaming)") : tr("flip model, độ trễ khung = 1"))
                           .arg(s.qualityLevel));
    counters_->setText(tr("Bỏ khung (hàng đợi): %1  •  Lỗi giải mã: %2  •  Kết nối lại: %3  •  Keyframe: %4  •  "
                          "iPhone: mã hóa %5 ms, bỏ %6 khung, bộ nhớ %7 MB")
                           .arg(s.queueDrops)
                           .arg(s.decodeErrors)
                           .arg(s.reconnects)
                           .arg(s.keyframes)
                           .arg(s.deviceEncodeUs / 1000.0, 0, 'f', 1)
                           .arg(s.deviceDropped)
                           .arg(s.deviceMemKB / 1024.0, 0, 'f', 1));
}

}  // namespace pcm::ui
