#include <QHBoxLayout>
#include <QHeaderView>

#include "AppController.h"
#include "Pages.h"
#include "Widgets.h"
#include "device/DeviceManager.h"

namespace pcm::ui {

DevicesPage::DevicesPage(AppController* c, QWidget* parent) : QWidget(parent), c_(c) {
    auto* content = new QWidget;
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(28, 24, 28, 24);
    root->setSpacing(14);
    root->addWidget(pageTitle(tr("Thiết bị")));
    root->addWidget(mutedLabel(tr("easyMirror quản lý nhiều iPhone nhưng chỉ phản chiếu một thiết bị chính tại một thời điểm.")));

    table_ = new QTableWidget(0, 5);
    table_->setHorizontalHeaderLabels({tr("Tên"), tr("Model"), tr("iOS"), tr("Kết nối"), tr("Trạng thái")});
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table_->verticalHeader()->hide();
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setMinimumHeight(160);
    root->addWidget(table_);

    auto* row = new QHBoxLayout;
    pairBtn_ = new QPushButton(tr("Ghép nối / Tin cậy"));
    activeBtn_ = new QPushButton(tr("Đặt làm thiết bị chính"));
    refreshBtn_ = new QPushButton(tr("Làm mới"));
    auto* reveal = new QPushButton(tr("Hiện UDID đầy đủ"));
    reveal->setCheckable(true);
    row->addWidget(pairBtn_);
    row->addWidget(activeBtn_);
    row->addWidget(refreshBtn_);
    row->addStretch();
    row->addWidget(reveal);
    root->addLayout(row);

    QVBoxLayout* b = nullptr;
    auto* card = makeCard(tr("Thông tin thiết bị"), &b);
    details_ = new QLabel(tr("Chọn một thiết bị."));
    details_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    details_->setWordWrap(true);
    b->addWidget(details_);
    b->addWidget(mutedLabel(tr("Chỉ hiển thị thông tin Apple cho phép máy tính đã được tin cậy truy xuất. "
                               "easyMirror không đọc số serial, IMEI, số điện thoại và không lưu thông tin thiết bị.")));
    root->addWidget(card);
    root->addStretch();

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(makePage(content));

    auto* dm = c_->devices();
    connect(dm, &DeviceManager::deviceAdded, this, &DevicesPage::rebuild);
    connect(dm, &DeviceManager::deviceRemoved, this, &DevicesPage::rebuild);
    connect(dm, &DeviceManager::deviceUpdated, this, &DevicesPage::rebuild);
    connect(dm, &DeviceManager::activeChanged, this, &DevicesPage::rebuild);
    connect(table_, &QTableWidget::itemSelectionChanged, this, &DevicesPage::showDetails);
    auto selectedUdid = [this] {
        const auto rows = table_->selectionModel()->selectedRows();
        return rows.isEmpty() ? QString() : table_->item(rows.first().row(), 0)->data(Qt::UserRole).toString();
    };
    connect(pairBtn_, &QPushButton::clicked, this, [this, selectedUdid] { c_->devices()->pair(selectedUdid()); });
    connect(activeBtn_, &QPushButton::clicked, this, [this, selectedUdid] {
        const QString u = selectedUdid();
        if (u.isEmpty()) return;
        const bool wasMirroring = c_->mirroring();
        if (wasMirroring) c_->stopMirroring();
        c_->devices()->setActive(u);
        if (wasMirroring) c_->startMirroring();
    });
    connect(refreshBtn_, &QPushButton::clicked, this, [this, selectedUdid] { c_->devices()->refresh(selectedUdid()); });
    connect(reveal, &QPushButton::toggled, this, [this](bool on) {
        revealUdid_ = on;  // never persisted
        showDetails();
    });
    rebuild();
}

void DevicesPage::rebuild() {
    const QString keep = [&] {
        const auto rows = table_->selectionModel()->selectedRows();
        return rows.isEmpty() ? c_->devices()->activeUdid()
                              : table_->item(rows.first().row(), 0)->data(Qt::UserRole).toString();
    }();
    const auto list = c_->devices()->devices();
    table_->setRowCount(list.size());
    int r = 0, selectRow = -1;
    for (const DeviceInfo& d : list) {
        const bool active = d.udid == c_->devices()->activeUdid();
        auto* name = new QTableWidgetItem((active ? QStringLiteral("★ ") : QString()) + d.title());
        name->setData(Qt::UserRole, d.udid);
        table_->setItem(r, 0, name);
        table_->setItem(r, 1, new QTableWidgetItem(d.marketingName));
        table_->setItem(r, 2, new QTableWidgetItem(d.iosVersion));
        table_->setItem(r, 3, new QTableWidgetItem(QStringLiteral("USB • %1").arg(d.connector)));
        table_->setItem(r, 4, new QTableWidgetItem(pairStateText(d.pair)));
        if (d.udid == keep) selectRow = r;
        ++r;
    }
    if (selectRow >= 0) table_->selectRow(selectRow);
    showDetails();
}

void DevicesPage::showDetails() {
    const auto rows = table_->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        details_->setText(tr("Chưa có iPhone nào. Cắm cáp và mở khóa máy."));
        return;
    }
    const QString udid = table_->item(rows.first().row(), 0)->data(Qt::UserRole).toString();
    const DeviceInfo d = c_->devices()->device(udid);
    QString html = "<table cellspacing='4'>";
    auto add = [&html](const QString& k, const QString& v) {
        if (!v.isEmpty()) html += "<tr><td><b>" + k + "</b></td><td>" + v.toHtmlEscaped() + "</td></tr>";
    };
    add(tr("Tên"), d.name);
    add(tr("Model"), d.marketingName.isEmpty() ? d.productType : d.marketingName + " (" + d.productType + ")");
    add(tr("Phiên bản iOS"), d.iosVersion.isEmpty() ? QString() : d.iosVersion + " (" + d.buildVersion + ")");
    add(tr("Phần cứng"), d.hardwareModel);
    if (d.screenWidth > 0)
        add(tr("Độ phân giải"), QStringLiteral("%1 × %2 px @%3x").arg(d.screenWidth).arg(d.screenHeight).arg(d.screenScale));
    add(tr("Cổng"), d.connector);
    add(tr("Kết nối"), tr("USB (usbmuxd)"));
    if (d.batteryPercent >= 0)
        add(tr("Pin"), QStringLiteral("%1%").arg(d.batteryPercent) +
                           (d.charging ? tr(", đang sạc") : d.externalPower ? tr(", cắm nguồn") : QString()));
    add(tr("Ghép nối"), pairStateText(d.pair));
    add(tr("UDID"), revealUdid_ ? d.udid : DeviceManager::maskUdid(d.udid));
    add(tr("Kết nối lúc"), d.connectedAt.toString("HH:mm:ss dd/MM/yyyy"));
    add(tr("Lỗi gần nhất"), d.lastError);
    html += "</table>";
    if (!d.iosVersion.isEmpty() && !d.meetsMinimumIos())
        html += "<p>⚠ " + tr("easyMirror được thiết kế cho iOS 18 trở lên; phiên bản này chưa được kiểm thử.") + "</p>";
    details_->setText(html);
    pairBtn_->setEnabled(d.pair != PairState::Paired);
}

}  // namespace pcm::ui
