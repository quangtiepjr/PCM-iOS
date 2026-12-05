#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QSysInfo>
#include <QTextCursor>
#include <QUrl>

#include <algorithm>

#include "AppController.h"
#include "Pages.h"
#include "Widgets.h"
#include "core/Log.h"
#include "device/AppleSupport.h"
#include "perf/PerfMonitor.h"

namespace pcm::ui {

SettingsPage::SettingsPage(AppController* c, QWidget* parent) : QWidget(parent), c_(c) {
    auto* content = new QWidget;
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(28, 24, 28, 24);
    root->setSpacing(14);
    root->addWidget(pageTitle(tr("Cài đặt")));

    QVBoxLayout* b = nullptr;
    auto* stream = makeCard(tr("Truyền hình ảnh"), &b);
    auto* f = new QFormLayout;
    codec_ = new QComboBox;
    codec_->addItem("H.264 (tương thích rộng, độ trễ thấp nhất)", "h264");
    codec_->addItem("HEVC / H.265 (nét hơn ở cùng bitrate)", "hevc");
    f->addRow(tr("Codec"), codec_);
    fps_ = new QComboBox;
    fps_->addItem("30 FPS", 30);
    fps_->addItem("60 FPS", 60);
    fps_->addItem(tr("120 FPS (nếu iPhone ProMotion và ReplayKit cấp đủ)"), 120);
    f->addRow(tr("Tốc độ khung hình"), fps_);
    auto* brRow = new QHBoxLayout;
    bitrate_ = new QSlider(Qt::Horizontal);
    bitrate_->setRange(2, 40);
    bitrateLabel_ = new QLabel;
    bitrateLabel_->setMinimumWidth(70);
    brRow->addWidget(bitrate_, 1);
    brRow->addWidget(bitrateLabel_);
    f->addRow(tr("Bitrate"), brRow);
    connect(bitrate_, &QSlider::valueChanged, this, [this](int v) { bitrateLabel_->setText(QString("%1 Mb/s").arg(v)); });
    res_ = new QComboBox;
    res_->addItem(tr("Gốc của iPhone"), 0);
    res_->addItem(tr("Cạnh dài 1920 px"), 1920);
    res_->addItem(tr("Cạnh dài 1600 px"), 1600);
    res_->addItem(tr("Cạnh dài 1280 px"), 1280);
    res_->addItem(tr("Cạnh dài 960 px"), 960);
    f->addRow(tr("Độ phân giải"), res_);
    keyInterval_ = new QSpinBox;
    keyInterval_->setRange(250, 10000);
    keyInterval_->setSingleStep(250);
    keyInterval_->setSuffix(" ms");
    f->addRow(tr("Chu kỳ keyframe"), keyInterval_);
    b->addLayout(f);
    lowLatency_ = new QCheckBox(tr("Chế độ độ trễ thấp (không chờ VSync, bộ mã hóa real-time)"));
    hwDecode_ = new QCheckBox(tr("Giải mã bằng GPU (D3D11VA)"));
    autoQuality_ = new QCheckBox(tr("Tự động giảm/tăng chất lượng theo hiệu năng máy"));
    autoStart_ = new QCheckBox(tr("Tự phản chiếu khi cắm iPhone"));
    for (auto* cb : {lowLatency_, hwDecode_, autoQuality_, autoStart_}) b->addWidget(cb);
    root->addWidget(stream);

    auto* look = makeCard(tr("Giao diện"), &b);
    auto* lf = new QFormLayout;
    theme_ = new QComboBox;
    theme_->addItem(tr("Theo Windows"), "system");
    theme_->addItem(tr("Sáng"), "light");
    theme_->addItem(tr("Tối"), "dark");
    lf->addRow(tr("Chủ đề"), theme_);
    b->addLayout(lf);
    tray_ = new QCheckBox(tr("Thu nhỏ xuống khay hệ thống khi đóng"));
    notify_ = new QCheckBox(tr("Thông báo khi iPhone kết nối / ngắt kết nối"));
    b->addWidget(tray_);
    b->addWidget(notify_);
    root->addWidget(look);

    auto* adv = makeCard(tr("Nâng cao & gỡ lỗi"), &b);
    auto* af = new QFormLayout;
    devicePort_ = new QSpinBox;
    devicePort_->setRange(1024, 65535);
    af->addRow(tr("Cổng PCM Companion trên iPhone"), devicePort_);
    debugTcp_ = new QLineEdit;
    debugTcp_->setPlaceholderText("127.0.0.1:41720 — để trống khi dùng iPhone thật");
    af->addRow(tr("Nguồn giả lập (TCP)"), debugTcp_);
    b->addLayout(af);
    verbose_ = new QCheckBox(tr("Ghi log chi tiết (debug)"));
    b->addWidget(verbose_);
    auto* row = new QHBoxLayout;
    auto* openLogs = new QPushButton(tr("Mở thư mục log"));
    auto* copyDiag = new QPushButton(tr("Sao chép thông tin chẩn đoán"));
    row->addWidget(openLogs);
    row->addWidget(copyDiag);
    row->addStretch();
    b->addLayout(row);
    log_ = new QPlainTextEdit;
    log_->setReadOnly(true);
    log_->setMinimumHeight(180);
    QFont mono;
    mono.setFamilies({"Cascadia Mono", "Consolas"});
    mono.setPointSize(9);
    log_->setFont(mono);
    b->addWidget(log_);
    auto* refreshLog = new QPushButton(tr("Tải lại log"));
    b->addWidget(refreshLog, 0, Qt::AlignLeft);
    root->addWidget(adv);

    auto* about = makeCard(tr("Giới thiệu"), &b);
    b->addWidget(new QLabel(tr("PCM-iOS %1 — PC Mirroring for iOS").arg(QApplication::applicationVersion())));
    b->addWidget(mutedLabel(tr("Dùng Qt 6, FFmpeg (LGPL), libimobiledevice/libusbmuxd/libplist (LGPL-2.1), spdlog. "
                               "Danh sách giấy phép: THIRD_PARTY_NOTICES.md. Không thu thập dữ liệu, không gửi gì ra Internet.")));
    root->addWidget(about);

    auto* applyBtn = new QPushButton(tr("Áp dụng"));
    applyBtn->setObjectName("primary");
    root->addWidget(applyBtn, 0, Qt::AlignLeft);
    root->addStretch();

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(makePage(content));

    connect(applyBtn, &QPushButton::clicked, this, &SettingsPage::apply);
    connect(openLogs, &QPushButton::clicked, this,
            [] { QDesktopServices::openUrl(QUrl::fromLocalFile(AppSettings::logDir())); });
    auto reloadLog = [this] {
        QStringList lines;
        for (const auto& l : log::recentLines(400)) lines << QString::fromStdString(l);
        log_->setPlainText(lines.join('\n'));
        log_->moveCursor(QTextCursor::End);
    };
    connect(refreshLog, &QPushButton::clicked, this, reloadLog);
    connect(copyDiag, &QPushButton::clicked, this, [this] {
        const auto st = checkAppleSupport();
        const PerfSnapshot& p = c_->perf()->last();
        QString d;
        d += QString("PCM-iOS %1 on %2 (%3)\n")
                 .arg(QApplication::applicationVersion(), QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture());
        d += QString("Apple service installed=%1 running=%2 usbmux=%3\n")
                 .arg(QString::fromLatin1(st.serviceInstalled ? "yes" : "no"),
                      QString::fromLatin1(st.serviceRunning ? "yes" : "no"),
                      QString::fromLatin1(st.usbmuxReachable ? "yes" : "no"));
        d += QString("Companion: %1 iOS %2 v%3\n")
                 .arg(QString::fromStdString(c_->hello().deviceName), QString::fromStdString(c_->hello().osVersion),
                      QString::fromStdString(c_->hello().appVersion));
        d += QString("Decoder: %1, %2x%3, fps %4, glass %5 ms, drops %6\n")
                 .arg(p.decoder).arg(p.videoWidth).arg(p.videoHeight).arg(p.presentFps, 0, 'f', 0)
                 .arg(p.glassMs, 0, 'f', 1).arg(p.queueDrops);
        d += "--- recent log ---\n";
        for (const auto& l : log::recentLines(120)) d += QString::fromStdString(l) + '\n';
        QApplication::clipboard()->setText(d);  // UDIDs in the log are already masked
    });
    load();
    reloadLog();
}

void SettingsPage::load() {
    const AppSettings& s = c_->settings();
    codec_->setCurrentIndex(std::max(0, codec_->findData(s.codec)));
    fps_->setCurrentIndex(std::max(0, fps_->findData(s.fps)));
    bitrate_->setValue(s.bitrateMbps);
    bitrateLabel_->setText(QString("%1 Mb/s").arg(s.bitrateMbps));
    res_->setCurrentIndex(std::max(0, res_->findData(s.maxLongSide)));
    keyInterval_->setValue(s.keyframeIntervalMs);
    lowLatency_->setChecked(s.lowLatency);
    hwDecode_->setChecked(s.hwDecode);
    autoQuality_->setChecked(s.autoQuality);
    autoStart_->setChecked(s.autoStartMirroring);
    theme_->setCurrentIndex(std::max(0, theme_->findData(s.theme)));
    tray_->setChecked(s.minimizeToTray);
    notify_->setChecked(s.notifications);
    devicePort_->setValue(s.devicePort);
    debugTcp_->setText(s.debugTcpEndpoint);
    verbose_->setChecked(s.verboseLog);
}

void SettingsPage::apply() {
    AppSettings& s = c_->settings();
    const QString oldTheme = s.theme;
    s.codec = codec_->currentData().toString();
    s.fps = fps_->currentData().toInt();
    s.bitrateMbps = bitrate_->value();
    s.maxLongSide = res_->currentData().toInt();
    s.keyframeIntervalMs = keyInterval_->value();
    s.lowLatency = lowLatency_->isChecked();
    s.hwDecode = hwDecode_->isChecked();
    s.autoQuality = autoQuality_->isChecked();
    s.autoStartMirroring = autoStart_->isChecked();
    s.theme = theme_->currentData().toString();
    s.minimizeToTray = tray_->isChecked();
    s.notifications = notify_->isChecked();
    s.devicePort = devicePort_->value();
    s.debugTcpEndpoint = debugTcp_->text().trimmed();
    s.verboseLog = verbose_->isChecked();
    c_->applySettings();
    if (oldTheme != s.theme) emit themeChanged();
}

}  // namespace pcm::ui
