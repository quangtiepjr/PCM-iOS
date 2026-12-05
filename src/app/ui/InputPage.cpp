#include <QButtonGroup>
#include <QFormLayout>
#include <QHBoxLayout>

#include "AppController.h"
#include "Pages.h"
#include "Widgets.h"
#include "control/ControlBackend.h"
#include "control/SerialPort.h"

namespace pcm::ui {

InputPage::InputPage(AppController* c, QWidget* parent) : QWidget(parent), c_(c) {
    auto* content = new QWidget;
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(28, 24, 28, 24);
    root->setSpacing(14);
    root->addWidget(pageTitle(tr("Bàn phím & chuột")));
    root->addWidget(mutedLabel(tr(
        "iOS không cho phép gửi thao tác chạm qua cáp USB tới iPhone chưa jailbreak. PCM-iOS dùng các kênh hợp lệ: "
        "iPhone nhận PC như một chuột/bàn phím Bluetooth (AssistiveTouch), hoặc WebDriverAgent khi bật Developer Mode.")));

    QVBoxLayout* b = nullptr;
    auto* backendCard = makeCard(tr("Phương thức điều khiển"), &b);
    rNone_ = new QRadioButton(tr("Chỉ xem — không điều khiển"));
    rBridge_ = new QRadioButton(tr("Bridge BLE HID (khuyến nghị) — board ESP32-S3/nRF52840 cắm USB, độ trễ thấp, 1 điểm chạm"));
    rWinBle_ = new QRadioButton(tr("Bluetooth của máy tính (thử nghiệm) — cần adapter hỗ trợ LE peripheral"));
    rWda_ = new QRadioButton(tr("WebDriverAgent — đa chạm, gõ Unicode; cần Developer Mode, trễ ~150–400 ms"));
    auto* group = new QButtonGroup(this);
    for (auto* r : {rNone_, rBridge_, rWinBle_, rWda_}) {
        group->addButton(r);
        b->addWidget(r);
    }
    status_ = mutedLabel({});
    b->addWidget(status_);
    root->addWidget(backendCard);

    auto* bridgeCard = makeCard(tr("Bridge BLE HID"), &b);
    auto* f = new QFormLayout;
    auto* portRow = new QHBoxLayout;
    port_ = new QComboBox;
    port_->setMinimumWidth(260);
    auto* refresh = new QPushButton(tr("Quét lại"));
    connect(refresh, &QPushButton::clicked, this, &InputPage::refreshPorts);
    portRow->addWidget(port_, 1);
    portRow->addWidget(refresh);
    f->addRow(tr("Cổng COM"), portRow);
    bridgeMode_ = new QComboBox;
    bridgeMode_->addItems({tr("Chuột + bàn phím"), tr("Chỉ bàn phím (gõ văn bản có Shift)"), tr("Chỉ chuột")});
    f->addRow(tr("Chế độ"), bridgeMode_);
    b->addLayout(f);
    b->addWidget(mutedLabel(tr("Trên iPhone: Cài đặt > Bluetooth > ghép nối \"PCM-iOS HID\"; Cài đặt > Trợ năng > Cảm ứng > "
                               "AssistiveTouch > Bật. iOS có thể bỏ phím Shift khi thiết bị vừa là chuột vừa là bàn phím: "
                               "chuyển sang \"Chỉ bàn phím\" khi cần gõ nhiều chữ hoa, hoặc dùng nút Gửi văn bản.")));
    root->addWidget(bridgeCard);

    auto* ptrCard = makeCard(tr("Con trỏ AssistiveTouch"), &b);
    auto* pf = new QFormLayout;
    cpp_ = new QDoubleSpinBox;
    cpp_->setRange(0.1, 20.0);
    cpp_->setDecimals(3);
    cpp_->setSingleStep(0.05);
    pf->addRow(tr("Hệ số (đơn vị HID / point)"), cpp_);
    maxStep_ = new QSpinBox;
    maxStep_->setRange(1, 127);
    pf->addRow(tr("Bước tối đa mỗi báo cáo"), maxStep_);
    rehome_ = new QSpinBox;
    rehome_->setRange(0, 100);
    rehome_->setSpecialValueText(tr("không"));
    pf->addRow(tr("Về góc sau mỗi N lần chạm"), rehome_);
    b->addLayout(pf);
    auto* calib = new QPushButton(tr("Hiệu chỉnh tự động…"));
    connect(calib, &QPushButton::clicked, c_, &AppController::startCalibration);
    b->addWidget(calib, 0, Qt::AlignLeft);
    b->addWidget(mutedLabel(tr("iOS chỉ nhận chuyển động tương đối. PCM-iOS đưa con trỏ về góc trên-trái rồi tính đường đi. "
                               "Hiệu chỉnh một lần, sau đó đặt Tracking Speed của AssistiveTouch cố định.")));
    root->addWidget(ptrCard);

    auto* kbCard = makeCard(tr("Bàn phím, chuột và game"), &b);
    ctrlCmd_ = new QCheckBox(tr("Dùng Ctrl như phím ⌘ Command (Ctrl+C, Ctrl+V, Ctrl+A…)"));
    hover_ = new QCheckBox(tr("Con trỏ iPhone đi theo chuột khi rê (khuyến nghị: click trúng và nhanh hơn)"));
    b->addWidget(ctrlCmd_);
    b->addWidget(hover_);
    auto* kf = new QFormLayout;
    rightClick_ = new QComboBox;
    rightClick_->addItems({tr("Nhấn giữ (menu ngữ cảnh)"), tr("Quay lại"), tr("Màn hình chính"), tr("Không làm gì")});
    kf->addRow(tr("Chuột phải"), rightClick_);
    lookSens_ = new QDoubleSpinBox;
    lookSens_->setRange(0.1, 10.0);
    lookSens_->setSingleStep(0.1);
    kf->addRow(tr("Độ nhạy chuột (camera game)"), lookSens_);
    wdaPort_ = new QSpinBox;
    wdaPort_->setRange(1, 65535);
    kf->addRow(tr("Cổng WebDriverAgent trên iPhone"), wdaPort_);
    b->addLayout(kf);
    root->addWidget(kbCard);

    auto* keys = makeCard(tr("Phím tắt của PCM-iOS"), &b);
    b->addWidget(new QLabel(tr("F11 / Ctrl+Alt+F: toàn màn hình  •  Ctrl+Alt+H: Home  •  Ctrl+Alt+M: khóa chuột  •  "
                               "Ctrl+Alt+K: bật/tắt Key Mapping  •  Ctrl+Alt+G: Gaming Mode  •  Ctrl+Alt+S: chụp màn hình  •  "
                               "Ctrl+Alt+T: gửi văn bản  •  Ctrl+Alt: thoát khóa chuột")));
    root->addWidget(keys);

    auto* applyBtn = new QPushButton(tr("Áp dụng"));
    applyBtn->setObjectName("primary");
    connect(applyBtn, &QPushButton::clicked, this, &InputPage::apply);
    root->addWidget(applyBtn, 0, Qt::AlignLeft);
    root->addStretch();

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(makePage(content));

    connect(c_, &AppController::backendStatus, this, [this](const QString& t, bool ready) {
        status_->setText((ready ? QStringLiteral("● ") : QStringLiteral("○ ")) + t);
    });
    connect(c_, &AppController::calibrationResult, this, [this](double v) { cpp_->setValue(v); });
    refreshPorts();
    load();
}

void InputPage::refreshPorts() {
    const QString current = c_->settings().comPort;
    port_->clear();
    port_->addItem(tr("Tự động dò"), QString());
    for (const auto& p : SerialPort::enumerate()) {
        port_->addItem((p.likelyBridge ? QStringLiteral("★ ") : QString()) + p.port + " — " + p.description, p.port);
    }
    const int i = port_->findData(current);
    port_->setCurrentIndex(i >= 0 ? i : 0);
}

void InputPage::load() {
    const AppSettings& s = c_->settings();
    rNone_->setChecked(s.backend == "none");
    rBridge_->setChecked(s.backend == "hid-bridge");
    rWinBle_->setChecked(s.backend == "win-ble");
    rWda_->setChecked(s.backend == "wda");
    bridgeMode_->setCurrentIndex(s.bridgeMode);
    cpp_->setValue(s.countsPerPoint);
    maxStep_->setValue(s.maxStep);
    rehome_->setValue(s.rehomeEvery);
    ctrlCmd_->setChecked(s.ctrlAsCommand);
    hover_->setChecked(s.hoverFollow);
    rightClick_->setCurrentIndex(s.rightClick);
    lookSens_->setValue(s.lookSensitivity);
    wdaPort_->setValue(s.wdaPort);
    if (c_->backend()) status_->setText(c_->backend()->status());
}

void InputPage::apply() {
    AppSettings& s = c_->settings();
    const QString before = s.backend;
    s.backend = rBridge_->isChecked() ? "hid-bridge" : rWinBle_->isChecked() ? "win-ble" : rWda_->isChecked() ? "wda" : "none";
    const QString oldPort = s.comPort;
    s.comPort = port_->currentData().toString();
    s.bridgeMode = bridgeMode_->currentIndex();
    s.countsPerPoint = cpp_->value();
    s.maxStep = maxStep_->value();
    s.rehomeEvery = rehome_->value();
    s.ctrlAsCommand = ctrlCmd_->isChecked();
    s.hoverFollow = hover_->isChecked();
    s.rightClick = rightClick_->currentIndex();
    s.lookSensitivity = lookSens_->value();
    s.wdaPort = wdaPort_->value();
    if (before != s.backend || oldPort != s.comPort) c_->restartBackend();
    else c_->applySettings();
}

}  // namespace pcm::ui
