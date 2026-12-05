#include <QApplication>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>

#include "AppController.h"
#include "Pages.h"
#include "Widgets.h"
#include "device/AppleSupport.h"
#include "device/DeviceManager.h"

namespace pcm::ui {

DashboardPage::DashboardPage(AppController* c, QWidget* parent) : QWidget(parent), c_(c) {
    auto* content = new QWidget;
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(28, 24, 28, 24);
    root->setSpacing(16);
    root->addWidget(pageTitle(tr("Tổng quan")));
    root->addWidget(mutedLabel(tr("Phản chiếu và điều khiển iPhone qua cáp USB. Trạng thái các thành phần ở bên dưới.")));

    auto* grid = new QGridLayout;
    grid->setSpacing(14);

    QVBoxLayout* b = nullptr;
    auto* devCard = makeCard(tr("iPhone"), &b);
    devName_ = new QLabel(tr("Chưa kết nối"));
    devName_->setObjectName("metricValue");
    devDetail_ = mutedLabel(tr("Cắm iPhone bằng cáp USB-A/Lightning hoặc USB-C."));
    b->addWidget(devName_);
    b->addWidget(devDetail_);
    auto* devBtn = new QPushButton(tr("Quản lý thiết bị"));
    connect(devBtn, &QPushButton::clicked, this, [this] { emit navigate(1); });
    b->addWidget(devBtn, 0, Qt::AlignLeft);
    grid->addWidget(devCard, 0, 0);

    auto* streamCard = makeCard(tr("Phát màn hình"), &b);
    streamState_ = new QLabel(tr("Chưa phát"));
    streamState_->setWordWrap(true);
    b->addWidget(streamState_);
    mirrorBtn_ = new QPushButton(tr("Bắt đầu phản chiếu"));
    mirrorBtn_->setObjectName("primary");
    connect(mirrorBtn_, &QPushButton::clicked, c_, &AppController::toggleMirroring);
    auto* openMirror = new QPushButton(tr("Mở màn hình"));
    connect(openMirror, &QPushButton::clicked, this, [this] { emit navigate(2); });
    auto* row = new QHBoxLayout;
    row->addWidget(mirrorBtn_);
    row->addWidget(openMirror);
    row->addStretch();
    b->addLayout(row);
    grid->addWidget(streamCard, 0, 1);

    auto* ctlCard = makeCard(tr("Bàn phím & chuột"), &b);
    backendState_ = new QLabel(tr("Chưa cấu hình"));
    backendState_->setWordWrap(true);
    b->addWidget(backendState_);
    auto* ctlBtn = new QPushButton(tr("Cấu hình điều khiển"));
    connect(ctlBtn, &QPushButton::clicked, this, [this] { emit navigate(3); });
    b->addWidget(ctlBtn, 0, Qt::AlignLeft);
    grid->addWidget(ctlCard, 1, 0);

    auto* appleCard = makeCard(tr("Thành phần Apple trên Windows"), &b);
    appleState_ = new QLabel(tr("Đang kiểm tra…"));
    appleState_->setWordWrap(true);
    b->addWidget(appleState_);
    b->addWidget(mutedLabel(tr("libimobiledevice %1 • usbmuxd do Apple Mobile Device Service cung cấp")
                                .arg(libimobiledeviceVersion())));
    grid->addWidget(appleCard, 1, 1);
    root->addLayout(grid);

    auto* steps = makeCard(tr("Lần đầu sử dụng"), &b);
    b->addWidget(new QLabel(tr(
        "1. Cài \"Apple Devices\" (Microsoft Store) hoặc iTunes để có Apple Mobile Device Support.\n"
        "2. Cắm iPhone, mở khóa và chạm \"Tin cậy\" khi được hỏi.\n"
        "3. Cài easyMirror trên iPhone, mở app và bấm \"Bắt đầu phát\" (ReplayKit).\n"
        "4. Điều khiển: cắm bridge BLE HID, ghép nối Bluetooth trên iPhone và bật AssistiveTouch.\n"
        "Chi tiết: docs/FIRST_CONNECTION.md")));
    root->addWidget(steps);
    root->addStretch();

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(makePage(content));

    connect(c_->devices(), &DeviceManager::deviceUpdated, this, &DashboardPage::refreshDevice);
    connect(c_->devices(), &DeviceManager::deviceRemoved, this, &DashboardPage::refreshDevice);
    connect(c_->devices(), &DeviceManager::activeChanged, this, &DashboardPage::refreshDevice);
    connect(c_, &AppController::streamStateChanged, this,
            [this](const QString& t, bool) { streamState_->setText(t); });
    connect(c_, &AppController::mirroringChanged, this, [this](bool on) {
        mirrorBtn_->setText(on ? tr("Dừng phản chiếu") : tr("Bắt đầu phản chiếu"));
    });
    connect(c_, &AppController::backendStatus, this, [this](const QString& t, bool ready) {
        backendState_->setText((ready ? QStringLiteral("● ") : QStringLiteral("○ ")) + t);
    });
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &DashboardPage::refreshApple);
    timer->start(5000);
    refreshApple();
}

void DashboardPage::refreshDevice() {
    const QString udid = c_->devices()->activeUdid();
    if (udid.isEmpty() || !c_->devices()->hasDevice(udid)) {
        devName_->setText(tr("Chưa kết nối"));
        devDetail_->setText(tr("Cắm iPhone bằng cáp USB-A/Lightning hoặc USB-C."));
        return;
    }
    const DeviceInfo d = c_->devices()->device(udid);
    devName_->setText(d.title());
    QStringList parts;
    if (!d.marketingName.isEmpty()) parts << d.marketingName;
    if (!d.iosVersion.isEmpty()) parts << "iOS " + d.iosVersion;
    if (d.batteryPercent >= 0) parts << tr("Pin %1%%2").arg(d.batteryPercent).arg(d.charging ? tr(" (đang sạc)") : "");
    parts << pairStateText(d.pair);
    if (!d.iosVersion.isEmpty() && !d.meetsMinimumIos()) parts << tr("⚠ easyMirror hỗ trợ iOS 18 trở lên");
    devDetail_->setText(parts.join("  •  "));
}

void DashboardPage::refreshApple() {
    QPointer<DashboardPage> self(this);
    QThreadPool::globalInstance()->start([self] {
        const AppleSupportStatus st = checkAppleSupport();
        QMetaObject::invokeMethod(qApp, [self, st] {
            if (self) self->appleState_->setText((st.ok() ? QStringLiteral("● ") : QStringLiteral("⚠ ")) + st.detail);
        });
    });
}

}  // namespace pcm::ui
