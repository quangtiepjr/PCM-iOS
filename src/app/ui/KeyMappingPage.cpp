#include <QApplication>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineF>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QSplitter>

#include <algorithm>

#include "AppController.h"
#include "Pages.h"
#include "Theme.h"
#include "Widgets.h"
#include "render/VideoWidget.h"

namespace pcm::ui {

// Shows a snapshot of the iPhone screen with the profile's touch points; click
// to select, drag to move, double-click on empty space to add a tap.
class MapCanvas : public QWidget {
    Q_OBJECT
public:
    explicit MapCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumSize(420, 240);
        setMouseTracking(true);
    }
    void setProfile(mapping::Profile* p) {
        profile_ = p;
        update();
    }
    void setBackground(const QImage& img) {
        bg_ = img;
        update();
    }
    void setSelected(int i) {
        selected_ = i;
        update();
    }
    void setPickSecondPoint(bool on) { pickSecond_ = on; }

signals:
    void selected(int index);
    void moved(int index);
    void addRequested(control::NormPoint p);

protected:
    QRectF area() const {
        const double aspect = !bg_.isNull() ? static_cast<double>(bg_.width()) / bg_.height()
                                            : (profile_ && !profile_->landscape ? 9.0 / 19.5 : 19.5 / 9.0);
        double w = width(), h = w / aspect;
        if (h > height()) {
            h = height();
            w = h * aspect;
        }
        return {(width() - w) / 2, (height() - h) / 2, w, h};
    }
    QPointF toPx(control::NormPoint p) const {
        const QRectF a = area();
        return {a.x() + p.x * a.width(), a.y() + p.y * a.height()};
    }
    control::NormPoint toNorm(const QPointF& px) const {
        const QRectF a = area();
        return {static_cast<float>(std::clamp((px.x() - a.x()) / a.width(), 0.0, 1.0)),
                static_cast<float>(std::clamp((px.y() - a.y()) / a.height(), 0.0, 1.0))};
    }
    int hit(const QPointF& px) const {
        if (!profile_) return -1;
        for (int i = static_cast<int>(profile_->mappings.size()) - 1; i >= 0; --i)
            if (QLineF(toPx(profile_->mappings[static_cast<size_t>(i)].point), px).length() < 18) return i;
        return -1;
    }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF a = area();
        if (!bg_.isNull()) p.drawImage(a, bg_);
        else p.fillRect(a, isDark() ? QColor("#0E0F11") : QColor("#D8DCE3"));
        p.setPen(QPen(isDark() ? QColor("#55585F") : QColor("#9AA0A9"), 1));
        p.drawRect(a);
        if (!profile_) return;
        QFont f = font();
        f.setBold(true);
        p.setFont(f);
        for (int i = 0; i < static_cast<int>(profile_->mappings.size()); ++i) {
            const auto& m = profile_->mappings[static_cast<size_t>(i)];
            const QPointF c = toPx(m.point);
            const bool sel = i == selected_;
            QColor col = sel ? accent() : QColor(255, 255, 255, 220);
            if (m.type == mapping::MappingType::Joystick || m.type == mapping::MappingType::MouseLook) {
                const double r = m.radius * a.height();
                p.setPen(QPen(col, 2, Qt::DashLine));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(c, r, r);
            }
            if (m.type == mapping::MappingType::Swipe) {
                p.setPen(QPen(col, 2));
                p.drawLine(c, toPx(m.point2));
                p.drawEllipse(toPx(m.point2), 4, 4);
            }
            p.setPen(QPen(QColor(0, 0, 0, 160), 1));
            p.setBrush(col);
            p.drawEllipse(c, 13, 13);
            QString t;
            switch (m.type) {
                case mapping::MappingType::Joystick:
                    t = QString::fromStdString(hid::name(m.up) + hid::name(m.left) + hid::name(m.down) + hid::name(m.right));
                    break;
                case mapping::MappingType::MouseLook: t = QStringLiteral("👁"); break;
                default: t = m.key ? QString::fromStdString(hid::name(m.key)) : QStringLiteral("?");
            }
            if (t.size() > 5) t = t.left(5);
            p.setPen(sel ? Qt::white : Qt::black);
            p.drawText(QRectF(c.x() - 30, c.y() - 9, 60, 18), Qt::AlignCenter, t);
        }
    }

    void mousePressEvent(QMouseEvent* e) override {
        if (!profile_) return;
        if (pickSecond_ && selected_ >= 0) {
            profile_->mappings[static_cast<size_t>(selected_)].point2 = toNorm(e->position());
            pickSecond_ = false;
            emit moved(selected_);
            update();
            return;
        }
        selected_ = hit(e->position());
        dragging_ = selected_ >= 0;
        emit selected(selected_);
        update();
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (!dragging_ || selected_ < 0 || !profile_) return;
        profile_->mappings[static_cast<size_t>(selected_)].point = toNorm(e->position());
        emit moved(selected_);
        update();
    }
    void mouseReleaseEvent(QMouseEvent*) override { dragging_ = false; }
    void mouseDoubleClickEvent(QMouseEvent* e) override {
        if (hit(e->position()) < 0 && area().contains(e->position())) emit addRequested(toNorm(e->position()));
    }

private:
    mapping::Profile* profile_ = nullptr;
    QImage bg_;
    int selected_ = -1;
    bool dragging_ = false;
    bool pickSecond_ = false;
};

KeyMappingPage::KeyMappingPage(AppController* c, QWidget* parent) : QWidget(parent), c_(c) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 24, 28, 18);
    root->setSpacing(12);
    root->addWidget(pageTitle(tr("Key Mapping")));
    root->addWidget(mutedLabel(tr(
        "Gán phím/chuột PC thành thao tác chạm cho từng game. Nhấp đúp lên ảnh để thêm điểm, kéo để di chuyển. "
        "Lưu ý: Bluetooth HID chỉ có 1 con trỏ nên không chạy song song joystick + camera; WebDriverAgent đa chạm "
        "nhưng thực hiện cử chỉ sau khi thả phím.")));

    auto* split = new QSplitter;
    // Profiles
    auto* left = new QWidget;
    auto* ll = new QVBoxLayout(left);
    ll->setContentsMargins(0, 0, 0, 0);
    list_ = new QListWidget;
    ll->addWidget(list_, 1);
    auto* grid = new QGridLayout;
    auto* bNew = new QPushButton(tr("Mới"));
    auto* bDup = new QPushButton(tr("Nhân bản"));
    auto* bDel = new QPushButton(tr("Xóa"));
    auto* bImp = new QPushButton(tr("Nhập…"));
    auto* bExp = new QPushButton(tr("Xuất…"));
    auto* bAct = new QPushButton(tr("Kích hoạt"));
    bAct->setObjectName("primary");
    grid->addWidget(bNew, 0, 0);
    grid->addWidget(bDup, 0, 1);
    grid->addWidget(bDel, 1, 0);
    grid->addWidget(bImp, 1, 1);
    grid->addWidget(bExp, 2, 0);
    grid->addWidget(bAct, 2, 1);
    ll->addLayout(grid);
    split->addWidget(left);

    // Canvas
    auto* mid = new QWidget;
    auto* ml = new QVBoxLayout(mid);
    ml->setContentsMargins(0, 0, 0, 0);
    canvas_ = new MapCanvas;
    ml->addWidget(canvas_, 1);
    auto* crow = new QHBoxLayout;
    auto* snap = new QPushButton(glyphIcon(Glyph::Camera), tr("Lấy khung hình hiện tại"));
    auto* addTap = new QPushButton(tr("+ Chạm"));
    auto* addJoy = new QPushButton(tr("+ Joystick WASD"));
    auto* addLook = new QPushButton(tr("+ Camera chuột"));
    auto* delMap = new QPushButton(tr("Xóa điểm"));
    for (auto* b : {snap, addTap, addJoy, addLook, delMap}) crow->addWidget(b);
    crow->addStretch();
    ml->addLayout(crow);
    split->addWidget(mid);

    // Properties
    auto* right = new QWidget;
    auto* form = new QFormLayout(right);
    appHint_ = new QLineEdit;
    form->addRow(tr("Game / ứng dụng"), appHint_);
    landscape_ = new QCheckBox(tr("Màn hình ngang"));
    form->addRow(QString(), landscape_);
    type_ = new QComboBox;
    type_->addItems({tr("Chạm (giữ phím = giữ ngón)"), tr("Chạm lặp"), tr("Vuốt"), tr("Joystick"), tr("Camera chuột")});
    form->addRow(tr("Kiểu"), type_);
    label_ = new QLineEdit;
    form->addRow(tr("Nhãn"), label_);
    key_ = new KeyCaptureButton;
    form->addRow(tr("Phím"), key_);
    up_ = new KeyCaptureButton;
    down_ = new KeyCaptureButton;
    left_ = new KeyCaptureButton;
    right_ = new KeyCaptureButton;
    form->addRow(tr("Lên"), up_);
    form->addRow(tr("Xuống"), down_);
    form->addRow(tr("Trái"), left_);
    form->addRow(tr("Phải"), right_);
    radius_ = new QDoubleSpinBox;
    radius_->setRange(0.01, 0.5);
    radius_->setSingleStep(0.01);
    form->addRow(tr("Bán kính"), radius_);
    sens_ = new QDoubleSpinBox;
    sens_->setRange(0.1, 10);
    sens_->setSingleStep(0.1);
    form->addRow(tr("Độ nhạy"), sens_);
    duration_ = new QSpinBox;
    duration_->setRange(16, 2000);
    duration_->setSuffix(" ms");
    form->addRow(tr("Thời gian vuốt"), duration_);
    interval_ = new QSpinBox;
    interval_->setRange(40, 2000);
    interval_->setSuffix(" ms");
    form->addRow(tr("Chu kỳ lặp"), interval_);
    auto* pick2 = new QPushButton(tr("Chọn điểm kết thúc vuốt"));
    form->addRow(QString(), pick2);
    hint_ = mutedLabel(tr("Camera chuột không gán phím: tự bật khi Khóa chuột."));
    form->addRow(hint_);
    auto* save = new QPushButton(tr("Lưu profile"));
    save->setObjectName("primary");
    form->addRow(save);
    split->addWidget(right);
    split->setStretchFactor(1, 1);
    root->addWidget(split, 1);

    canvas_->setProfile(&profile_);

    connect(list_, &QListWidget::currentTextChanged, this, &KeyMappingPage::loadProfile);
    connect(canvas_, &MapCanvas::selected, this, &KeyMappingPage::selectMapping);
    auto addMapping = [this](mapping::MappingType t, control::NormPoint p) {
        mapping::Mapping m;
        m.type = t;
        m.point = p;
        if (t == mapping::MappingType::Joystick) {
            m.label = "Move";
            m.up = hid::fromName("W");
            m.down = hid::fromName("S");
            m.left = hid::fromName("A");
            m.right = hid::fromName("D");
            m.radius = 0.12f;
        } else if (t == mapping::MappingType::MouseLook) {
            m.label = "Camera";
            m.radius = 0.15f;
        }
        profile_.mappings.push_back(m);
        canvas_->update();
        selectMapping(static_cast<int>(profile_.mappings.size()) - 1);
    };
    connect(canvas_, &MapCanvas::addRequested, this,
            [addMapping](control::NormPoint p) { addMapping(mapping::MappingType::Tap, p); });
    connect(addTap, &QPushButton::clicked, this, [addMapping] { addMapping(mapping::MappingType::Tap, {0.85f, 0.75f}); });
    connect(addJoy, &QPushButton::clicked, this,
            [addMapping] { addMapping(mapping::MappingType::Joystick, {0.18f, 0.72f}); });
    connect(addLook, &QPushButton::clicked, this,
            [addMapping] { addMapping(mapping::MappingType::MouseLook, {0.7f, 0.45f}); });
    connect(delMap, &QPushButton::clicked, this, [this] {
        if (selected_ < 0 || selected_ >= static_cast<int>(profile_.mappings.size())) return;
        profile_.mappings.erase(profile_.mappings.begin() + selected_);
        selectMapping(-1);
        canvas_->update();
    });
    connect(pick2, &QPushButton::clicked, this, [this] { canvas_->setPickSecondPoint(true); });
    connect(snap, &QPushButton::clicked, this, [this] {
        auto* r = c_->video() ? c_->video()->renderer() : nullptr;
        if (!r) return;
        QPointer<KeyMappingPage> self(this);
        r->requestSnapshot([self](std::vector<uint8_t> bgra, int w, int h) {
            if (bgra.empty()) return;
            QImage img = QImage(bgra.data(), w, h, w * 4, QImage::Format_ARGB32).copy();
            QMetaObject::invokeMethod(qApp, [self, img] {
                if (!self) return;
                self->canvas_->setBackground(img);
                self->landscape_->setChecked(img.width() > img.height());
            });
        });
    });

    for (QWidget* w : std::initializer_list<QWidget*>{label_, appHint_}) {
        connect(static_cast<QLineEdit*>(w), &QLineEdit::textEdited, this, &KeyMappingPage::syncMappingFromEditor);
    }
    connect(type_, &QComboBox::currentIndexChanged, this, &KeyMappingPage::syncMappingFromEditor);
    connect(landscape_, &QCheckBox::toggled, this, &KeyMappingPage::syncMappingFromEditor);
    for (auto* k : {key_, up_, down_, left_, right_})
        connect(k, &KeyCaptureButton::captured, this, &KeyMappingPage::syncMappingFromEditor);
    for (auto* s : {radius_, sens_})
        connect(s, &QDoubleSpinBox::valueChanged, this, &KeyMappingPage::syncMappingFromEditor);
    for (auto* s : {duration_, interval_})
        connect(s, &QSpinBox::valueChanged, this, &KeyMappingPage::syncMappingFromEditor);
    connect(save, &QPushButton::clicked, this, &KeyMappingPage::saveProfile);

    connect(bNew, &QPushButton::clicked, this, [this] {
        const QString name = QInputDialog::getText(this, tr("Profile mới"), tr("Tên profile:"));
        if (name.trimmed().isEmpty()) return;
        mapping::Profile p;
        p.name = name.trimmed().toStdString();
        c_->keymaps().save(p);
        refreshList();
        list_->setCurrentRow(list_->count() - 1);
        auto items = list_->findItems(name.trimmed(), Qt::MatchExactly);
        if (!items.isEmpty()) list_->setCurrentItem(items.first());
    });
    connect(bDup, &QPushButton::clicked, this, [this] {
        if (profile_.name.empty()) return;
        mapping::Profile p = profile_;
        p.name += " (copy)";
        c_->keymaps().save(p);
        refreshList();
    });
    connect(bDel, &QPushButton::clicked, this, [this] {
        if (profile_.name.empty()) return;
        if (QMessageBox::question(this, tr("Xóa profile"), tr("Xóa \"%1\"?").arg(QString::fromStdString(profile_.name))) !=
            QMessageBox::Yes)
            return;
        c_->keymaps().remove(QString::fromStdString(profile_.name));
        profile_ = {};
        refreshList();
    });
    connect(bImp, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Nhập profile"), {}, "Key map (*.json)");
        if (path.isEmpty()) return;
        QString err;
        if (!c_->keymaps().importFile(path, &err)) QMessageBox::warning(this, tr("Nhập profile"), err);
        refreshList();
    });
    connect(bExp, &QPushButton::clicked, this, [this] {
        if (profile_.name.empty()) return;
        const QString path = QFileDialog::getSaveFileName(this, tr("Xuất profile"),
                                                          QString::fromStdString(profile_.name) + ".json", "Key map (*.json)");
        if (!path.isEmpty()) c_->keymaps().exportFile(profile_, path);
    });
    connect(bAct, &QPushButton::clicked, this, [this] {
        if (profile_.name.empty()) return;
        saveProfile();
        c_->activateProfile(QString::fromStdString(profile_.name));
        if (!c_->settings().mappingEnabled) c_->setMappingEnabled(true);
    });

    refreshList();
    selectMapping(-1);
}

void KeyMappingPage::refreshList() {
    const QString current = list_->currentItem() ? list_->currentItem()->text() : c_->settings().activeProfile;
    QSignalBlocker b(list_);
    list_->clear();
    list_->addItems(c_->keymaps().names());
    auto items = list_->findItems(current, Qt::MatchExactly);
    if (!items.isEmpty()) list_->setCurrentItem(items.first());
    else if (list_->count() > 0) list_->setCurrentRow(0);
    if (list_->currentItem()) loadProfile(list_->currentItem()->text());
}

void KeyMappingPage::loadProfile(const QString& name) {
    if (name.isEmpty()) return;
    if (auto p = c_->keymaps().load(name)) {
        profile_ = *p;
        loading_ = true;
        appHint_->setText(QString::fromStdString(profile_.appHint));
        landscape_->setChecked(profile_.landscape);
        loading_ = false;
        selectMapping(-1);
        canvas_->update();
    }
}

void KeyMappingPage::saveProfile() {
    if (profile_.name.empty()) return;
    QString err;
    if (!c_->keymaps().save(profile_, &err)) QMessageBox::warning(this, tr("Lưu profile"), err);
    if (c_->settings().activeProfile == QString::fromStdString(profile_.name)) c_->reloadActiveProfile();
}

void KeyMappingPage::selectMapping(int index) {
    selected_ = index;
    canvas_->setSelected(index);
    syncEditorFromMapping();
}

void KeyMappingPage::syncEditorFromMapping() {
    const bool has = selected_ >= 0 && selected_ < static_cast<int>(profile_.mappings.size());
    for (QWidget* w : std::initializer_list<QWidget*>{type_, label_, key_, up_, down_, left_, right_, radius_, sens_,
                                                       duration_, interval_})
        w->setEnabled(has);
    if (!has) return;
    loading_ = true;
    const auto& m = profile_.mappings[static_cast<size_t>(selected_)];
    type_->setCurrentIndex(static_cast<int>(m.type));
    label_->setText(QString::fromStdString(m.label));
    key_->setCode(m.key);
    up_->setCode(m.up);
    down_->setCode(m.down);
    left_->setCode(m.left);
    right_->setCode(m.right);
    radius_->setValue(m.radius);
    sens_->setValue(m.sensitivity);
    duration_->setValue(m.durationMs);
    interval_->setValue(m.intervalMs);
    const bool joy = m.type == mapping::MappingType::Joystick;
    for (auto* k : {up_, down_, left_, right_}) k->setVisible(joy);
    key_->setVisible(!joy);
    loading_ = false;
}

void KeyMappingPage::syncMappingFromEditor() {
    if (loading_) return;
    profile_.appHint = appHint_->text().toStdString();
    profile_.landscape = landscape_->isChecked();
    if (selected_ < 0 || selected_ >= static_cast<int>(profile_.mappings.size())) return;
    auto& m = profile_.mappings[static_cast<size_t>(selected_)];
    const auto newType = static_cast<mapping::MappingType>(type_->currentIndex());
    const bool typeChanged = newType != m.type;
    m.type = newType;
    m.label = label_->text().toStdString();
    m.key = key_->code();
    m.up = up_->code();
    m.down = down_->code();
    m.left = left_->code();
    m.right = right_->code();
    m.radius = static_cast<float>(radius_->value());
    m.sensitivity = static_cast<float>(sens_->value());
    m.durationMs = duration_->value();
    m.intervalMs = interval_->value();
    if (typeChanged) syncEditorFromMapping();
    canvas_->update();
}

}  // namespace pcm::ui

#include "KeyMappingPage.moc"
