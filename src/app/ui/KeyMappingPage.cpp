#include <QApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFontMetricsF>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineF>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QRegularExpression>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>
#include <QUrl>

#include <algorithm>

#include "AppController.h"
#include "mapping/EmulatorImport.h"
#include "Pages.h"
#include "Theme.h"
#include "Widgets.h"
#include "render/VideoWidget.h"

namespace pcm::ui {

using mapping::MappingType;

namespace {
struct TypeInfo {
    MappingType type;
    const char* name;  // editor list (index == MappingType value)
    const char* help;
};

// Order must follow the MappingType enum.
const TypeInfo kTypes[] = {
    {MappingType::Tap, QT_TRANSLATE_NOOP("KeyMappingPage", "Chạm (giữ phím = giữ ngón)"),
     QT_TRANSLATE_NOOP("KeyMappingPage", "Giữ phím = giữ ngón tại điểm. Dùng cho nút bắn, nhảy, nạp đạn, kỹ năng chạm.")},
    {MappingType::RepeatTap, QT_TRANSLATE_NOOP("KeyMappingPage", "Chạm lặp"),
     QT_TRANSLATE_NOOP("KeyMappingPage", "Giữ phím = chạm liên tục theo chu kỳ (bắn tự động, nhặt đồ, đánh thường).")},
    {MappingType::Swipe, QT_TRANSLATE_NOOP("KeyMappingPage", "Vuốt"),
     QT_TRANSLATE_NOOP("KeyMappingPage", "Nhấn phím = vuốt từ điểm đầu tới điểm cuối (bấm \"Chọn điểm cuối\").")},
    {MappingType::Joystick, QT_TRANSLATE_NOOP("KeyMappingPage", "D-pad / Joystick"),
     QT_TRANSLATE_NOOP("KeyMappingPage", "4 phím đẩy ngón quanh tâm joystick để di chuyển.")},
    {MappingType::MouseLook, QT_TRANSLATE_NOOP("KeyMappingPage", "Ngắm & xoay camera"),
     QT_TRANSLATE_NOOP("KeyMappingPage",
                       "Rê chuột để xoay camera/ngắm. Bật bằng phím chế độ bắn của profile (thường F1) hoặc nút "
                       "Khóa chuột; đặt Phím nếu muốn bật/tắt riêng.")},
    {MappingType::FreeLook, QT_TRANSLATE_NOOP("KeyMappingPage", "Nhìn tự do"),
     QT_TRANSLATE_NOOP("KeyMappingPage", "Giữ phím (thường Alt) rồi rê chuột để nhìn xung quanh mà không đổi hướng chạy.")},
    {MappingType::SkillCast, QT_TRANSLATE_NOOP("KeyMappingPage", "Kỹ năng MOBA (hướng theo chuột)"),
     QT_TRANSLATE_NOOP("KeyMappingPage",
                       "Giữ phím: ngón đặt lên nút kỹ năng và kéo theo hướng con trỏ so với nhân vật; nhả phím để "
                       "tung chiêu. Bán kính = tầm kéo tối đa. Đặt vị trí nhân vật bằng \"Chọn vị trí nhân vật\".")},
    {MappingType::MoveToCursor, QT_TRANSLATE_NOOP("KeyMappingPage", "Di chuyển theo chuột (MOBA)"),
     QT_TRANSLATE_NOOP("KeyMappingPage",
                       "Giữ phím (thường chuột phải): nhân vật chạy về phía con trỏ, như MOBA trên PC. Điểm = tâm "
                       "joystick.")},
    {MappingType::Zoom, QT_TRANSLATE_NOOP("KeyMappingPage", "Zoom (chụm 2 ngón)"),
     QT_TRANSLATE_NOOP("KeyMappingPage",
                       "Phím = phóng to, Phím 2 = thu nhỏ (thường lăn chuột). Cần 2 điểm chạm: chạy với "
                       "WebDriverAgent, không chạy qua Bluetooth.")},
    {MappingType::Macro, QT_TRANSLATE_NOOP("KeyMappingPage", "Macro (chuỗi chạm)"),
     QT_TRANSLATE_NOOP("KeyMappingPage",
                       "Nhấn phím = chạm lần lượt các bước. Bấm \"Ghi macro\" rồi bấm các điểm trên ảnh, bấm lại để "
                       "dừng. Mỗi bước: x,y,giữ ms,chờ ms.")},
};
constexpr int kTypeCount = static_cast<int>(sizeof(kTypes) / sizeof(kTypes[0]));

QString keyCap(hid::InputCode c) { return c ? QString::fromStdString(hid::shortName(c)) : QStringLiteral("?"); }
}  // namespace

// Shows a snapshot of the iPhone screen with the profile's controls, the way
// emulators show their game controls: click to select, drag to move,
// double-click on empty space to add a tap.
class MapCanvas : public QWidget {
    Q_OBJECT
public:
    enum class Pick { None, SwipeEnd, Origin, MacroStep };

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
    void setPick(Pick p) {
        pick_ = p;
        setCursor(p == Pick::None ? Qt::ArrowCursor : Qt::CrossCursor);
    }
    Pick pick() const { return pick_; }

signals:
    void selected(int index);
    void moved(int index);
    void addRequested(control::NormPoint p);
    void stepAdded(int index);
    void pickDone();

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
    QPointF offsetPx(control::NormPoint p, double dxH, double dyH) const {
        const QRectF a = area();
        return toPx(p) + QPointF(dxH * a.height(), dyH * a.height());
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

    void drawCap(QPainter& p, QPointF c, const QString& text, bool sel) {
        const QFontMetricsF fm(p.font());
        const double w = std::max(28.0, fm.horizontalAdvance(text) + 14), h = 22;
        const QRectF r(c.x() - w / 2, c.y() - h / 2, w, h);
        p.setPen(QPen(sel ? accent() : QColor(255, 255, 255, 200), sel ? 2 : 1));
        p.setBrush(QColor(0, 0, 0, 170));
        p.drawRoundedRect(r, h / 2, h / 2);
        p.setPen(Qt::white);
        p.drawText(r, Qt::AlignCenter, text);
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
            const QColor ringCol = sel ? accent() : QColor(255, 255, 255, 190);
            const double r = m.radius * a.height();
            switch (m.type) {
                case MappingType::Joystick:
                    p.setPen(QPen(ringCol, 2));
                    p.setBrush(QColor(0, 0, 0, 60));
                    p.drawEllipse(c, r, r);
                    drawCap(p, offsetPx(m.point, 0, -m.radius), keyCap(m.up), sel);
                    drawCap(p, offsetPx(m.point, -m.radius, 0), keyCap(m.left), sel);
                    drawCap(p, offsetPx(m.point, 0, m.radius), keyCap(m.down), sel);
                    drawCap(p, offsetPx(m.point, m.radius, 0), keyCap(m.right), sel);
                    p.setPen(Qt::NoPen);
                    p.setBrush(ringCol);
                    p.drawEllipse(c, 5, 5);
                    continue;
                case MappingType::MouseLook:
                case MappingType::FreeLook:
                case MappingType::MoveToCursor:
                case MappingType::SkillCast:
                    p.setPen(QPen(ringCol, 2, Qt::DashLine));
                    p.setBrush(Qt::NoBrush);
                    p.drawEllipse(c, r, r);
                    if (m.type == MappingType::SkillCast || m.type == MappingType::MoveToCursor) {
                        const QPointF o = toPx(m.origin);
                        p.setPen(QPen(sel ? accent() : QColor(255, 210, 80, 200), sel ? 2 : 1, Qt::DotLine));
                        if (sel) p.drawLine(o, c);
                        p.setBrush(QColor(255, 210, 80, sel ? 220 : 120));
                        p.drawRect(QRectF(o.x() - 5, o.y() - 5, 10, 10));  // the character
                    }
                    break;
                case MappingType::Swipe:
                    p.setPen(QPen(ringCol, 2));
                    p.drawLine(c, toPx(m.point2));
                    p.setBrush(ringCol);
                    p.drawEllipse(toPx(m.point2), 4, 4);
                    break;
                case MappingType::Zoom:
                    p.setPen(QPen(ringCol, 2));
                    p.drawLine(offsetPx(m.point, -m.radius, 0), offsetPx(m.point, m.radius, 0));
                    break;
                case MappingType::Macro: {
                    p.setPen(QPen(ringCol, 1, Qt::DashLine));
                    QPointF prev = c;
                    int n = 1;
                    for (const auto& st : m.steps) {
                        const QPointF q = toPx(st.p);
                        if (n > 1) p.drawLine(prev, q);
                        p.setBrush(QColor(0, 0, 0, 170));
                        p.drawEllipse(q, 9, 9);
                        p.drawText(QRectF(q.x() - 9, q.y() - 9, 18, 18), Qt::AlignCenter, QString::number(n++));
                        prev = q;
                    }
                    break;
                }
                default: break;
            }
            QString t;
            switch (m.type) {
                case MappingType::MouseLook:
                    t = tr("Ngắm");
                    if (m.key || profile_->lockKey) t += QStringLiteral(" ") + keyCap(m.key ? m.key : profile_->lockKey);
                    break;
                case MappingType::Zoom: t = QStringLiteral("Zoom ") + keyCap(m.key); break;
                case MappingType::RepeatTap: t = keyCap(m.key) + QStringLiteral(" ×"); break;
                default: t = keyCap(m.key);
            }
            drawCap(p, c, t, sel);
        }
    }

    void mousePressEvent(QMouseEvent* e) override {
        if (!profile_) return;
        if (pick_ != Pick::None && selected_ >= 0 && selected_ < static_cast<int>(profile_->mappings.size())) {
            auto& m = profile_->mappings[static_cast<size_t>(selected_)];
            const auto pt = toNorm(e->position());
            switch (pick_) {
                case Pick::SwipeEnd: m.point2 = pt; break;
                case Pick::Origin: m.origin = pt; break;
                case Pick::MacroStep:
                    if (m.steps.empty()) m.point = pt;
                    m.steps.push_back({pt, 40, 80});
                    emit stepAdded(selected_);
                    update();
                    return;  // keep recording until the button is pressed again
                default: break;
            }
            setPick(Pick::None);
            emit moved(selected_);
            emit pickDone();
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
        auto& m = profile_->mappings[static_cast<size_t>(selected_)];
        const auto np = toNorm(e->position());
        // A macro moves with all its steps; everything else moves its anchor.
        if (m.type == MappingType::Macro && !m.steps.empty()) {
            const float dx = np.x - m.point.x, dy = np.y - m.point.y;
            for (auto& st : m.steps)
                st.p = {std::clamp(st.p.x + dx, 0.f, 1.f), std::clamp(st.p.y + dy, 0.f, 1.f)};
        }
        m.point = np;
        emit moved(selected_);
        update();
    }
    void mouseReleaseEvent(QMouseEvent*) override { dragging_ = false; }
    void mouseDoubleClickEvent(QMouseEvent* e) override {
        if (pick_ == Pick::None && hit(e->position()) < 0 && area().contains(e->position()))
            emit addRequested(toNorm(e->position()));
    }

private:
    mapping::Profile* profile_ = nullptr;
    QImage bg_;
    int selected_ = -1;
    bool dragging_ = false;
    Pick pick_ = Pick::None;
};

KeyMappingPage::KeyMappingPage(AppController* c, QWidget* parent) : QWidget(parent), c_(c) {
    setAcceptDrops(true);  // drop a BlueStacks / LDPlayer / QtScrcpy key map to import it
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 24, 28, 18);
    root->setSpacing(12);
    root->addWidget(pageHeader(tr("Key Mapping"), &saved_));
    root->addWidget(mutedLabel(tr(
        "Gán phím/chuột PC thành thao tác chạm, giống trình giả lập. Chọn profile của game, bấm \"Kích hoạt\", rồi "
        "chỉnh vị trí cho khớp màn hình của bạn: \"Lấy khung hình\" → kéo các nút. Bluetooth chỉ có 1 ngón: nút hành "
        "động mượn ngón của joystick/camera rồi trả lại.")));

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
    auto* bRestore = new QPushButton(tr("Khôi phục mẫu"));
    bRestore->setToolTip(tr("Chép lại các profile game có sẵn (ghi đè bản bạn đã sửa cùng tên)"));
    auto* bAct = new QPushButton(tr("Kích hoạt"));
    bAct->setObjectName("primary");
    grid->addWidget(bNew, 0, 0);
    grid->addWidget(bDup, 0, 1);
    grid->addWidget(bDel, 1, 0);
    grid->addWidget(bImp, 1, 1);
    grid->addWidget(bExp, 2, 0);
    grid->addWidget(bRestore, 2, 1);
    grid->addWidget(bAct, 3, 0, 1, 2);
    ll->addLayout(grid);
    split->addWidget(left);

    // Canvas
    auto* mid = new QWidget;
    auto* ml = new QVBoxLayout(mid);
    ml->setContentsMargins(0, 0, 0, 0);
    canvas_ = new MapCanvas;
    ml->addWidget(canvas_, 1);
    auto* crow = new QHBoxLayout;
    auto* snap = new QPushButton(glyphIcon(Glyph::Camera), tr("Lấy khung hình"));
    auto* add = new QToolButton;
    add->setText(tr("+ Thêm điều khiển"));
    add->setPopupMode(QToolButton::InstantPopup);
    auto* addMenu = new QMenu(add);
    for (int i = 0; i < kTypeCount; ++i) {
        const MappingType t = kTypes[i].type;
        addMenu->addAction(tr(kTypes[i].name), this, [this, t] {
            const control::NormPoint p = t == MappingType::Joystick || t == MappingType::MoveToCursor
                                             ? control::NormPoint{0.17f, 0.70f}
                                         : t == MappingType::MouseLook || t == MappingType::FreeLook
                                             ? control::NormPoint{0.65f, 0.40f}
                                             : control::NormPoint{0.85f, 0.70f};
            addMapping(t, p);
        });
    }
    add->setMenu(addMenu);
    auto* delMap = new QPushButton(tr("Xóa điều khiển"));
    for (QWidget* w : std::initializer_list<QWidget*>{snap, add, delMap}) crow->addWidget(w);
    crow->addStretch();
    ml->addLayout(crow);
    auto* orow = new QHBoxLayout;
    showHints_ = new QCheckBox(tr("Hiện phím trên màn hình game"));
    showHints_->setChecked(c_->settings().overlayKeys);
    hintOpacity_ = new QSlider(Qt::Horizontal);
    hintOpacity_->setRange(10, 100);
    hintOpacity_->setValue(c_->settings().overlayOpacity);
    hintOpacity_->setMaximumWidth(160);
    orow->addWidget(showHints_);
    orow->addSpacing(12);
    orow->addWidget(mutedLabel(tr("Độ đậm")));
    orow->addWidget(hintOpacity_);
    orow->addStretch();
    ml->addLayout(orow);
    split->addWidget(mid);

    // Properties
    auto* right = new QWidget;
    form_ = new QFormLayout(right);
    appHint_ = new QLineEdit;
    form_->addRow(tr("Game / ứng dụng"), appHint_);
    landscape_ = new QCheckBox(tr("Màn hình ngang"));
    form_->addRow(QString(), landscape_);
    lockKey_ = new KeyCaptureButton;
    lockKey_->setToolTip(tr("Nhấn phím này khi đang chơi để bật/tắt chế độ bắn (khóa chuột + ngắm), như F1 trên "
                            "BlueStacks. Ctrl+Backspace để bỏ."));
    form_->addRow(tr("Phím chế độ bắn"), lockKey_);
    auto* sep = new QFrame;
    sep->setFrameShape(QFrame::HLine);
    form_->addRow(sep);
    type_ = new QComboBox;
    for (int i = 0; i < kTypeCount; ++i) type_->addItem(tr(kTypes[i].name));
    form_->addRow(tr("Kiểu"), type_);
    label_ = new QLineEdit;
    form_->addRow(tr("Nhãn"), label_);
    key_ = new KeyCaptureButton;
    form_->addRow(tr("Phím"), key_);
    key2_ = new KeyCaptureButton;
    form_->addRow(tr("Phím 2 (thu nhỏ)"), key2_);
    up_ = new KeyCaptureButton;
    down_ = new KeyCaptureButton;
    left_ = new KeyCaptureButton;
    right_ = new KeyCaptureButton;
    form_->addRow(tr("Lên"), up_);
    form_->addRow(tr("Xuống"), down_);
    form_->addRow(tr("Trái"), left_);
    form_->addRow(tr("Phải"), right_);
    radius_ = new QDoubleSpinBox;
    radius_->setRange(0.0, 0.5);
    radius_->setSingleStep(0.01);
    form_->addRow(tr("Bán kính"), radius_);
    sens_ = new QDoubleSpinBox;
    sens_->setRange(0.1, 10);
    sens_->setSingleStep(0.1);
    form_->addRow(tr("Độ nhạy X (ngang)"), sens_);
    sensY_ = new QDoubleSpinBox;
    sensY_->setRange(0.1, 10);
    sensY_->setSingleStep(0.1);
    form_->addRow(tr("Độ nhạy Y (dọc)"), sensY_);
    invertY_ = new QCheckBox(tr("Đảo trục Y"));
    form_->addRow(QString(), invertY_);
    hold_ = new QCheckBox(tr("Chỉ khi giữ phím (vd. giữ chuột phải để xoay)"));
    form_->addRow(QString(), hold_);
    mode_ = new QComboBox;
    mode_->addItem(tr("Luôn hoạt động"));
    mode_->addItem(tr("Chỉ ở chế độ bắn (chuột bị khóa)"));
    mode_->addItem(tr("Chỉ ở chế độ con trỏ (chuột tự do)"));
    mode_->setToolTip(tr("Như BlueStacks: ở chế độ bắn chuột trái = bắn; ở chế độ con trỏ chuột trái = chạm bình "
                         "thường lên màn hình."));
    form_->addRow(tr("Hoạt động khi"), mode_);
    exitShooting_ = new QCheckBox(tr("Nhấn phím này thì thoát chế độ bắn (ba lô, bản đồ…)"));
    form_->addRow(QString(), exitShooting_);
    duration_ = new QSpinBox;
    duration_->setRange(16, 2000);
    duration_->setSuffix(" ms");
    form_->addRow(tr("Thời gian vuốt"), duration_);
    interval_ = new QSpinBox;
    interval_->setRange(40, 2000);
    interval_->setSuffix(" ms");
    form_->addRow(tr("Chu kỳ lặp"), interval_);
    steps_ = new QLineEdit;
    steps_->setPlaceholderText(QStringLiteral("0.80,0.70,40,80; 0.85,0.55,40,80"));
    form_->addRow(tr("Bước macro"), steps_);
    pickEnd_ = new QPushButton(tr("Chọn điểm cuối vuốt"));
    form_->addRow(QString(), pickEnd_);
    pickOrigin_ = new QPushButton(tr("Chọn vị trí nhân vật"));
    form_->addRow(QString(), pickOrigin_);
    recordMacro_ = new QPushButton(tr("Ghi macro"));
    recordMacro_->setCheckable(true);
    form_->addRow(QString(), recordMacro_);
    hint_ = mutedLabel({});
    hint_->setWordWrap(true);
    form_->addRow(hint_);
    form_->addRow(mutedLabel(tr("Mọi thay đổi được lưu tự động.")));
    split->addWidget(right);
    split->setStretchFactor(1, 1);
    root->addWidget(split, 1);

    canvas_->setProfile(&profile_);

    connect(list_, &QListWidget::currentTextChanged, this, &KeyMappingPage::loadProfile);
    connect(canvas_, &MapCanvas::selected, this, &KeyMappingPage::selectMapping);
    connect(canvas_, &MapCanvas::addRequested, this, [this](control::NormPoint p) { addMapping(MappingType::Tap, p); });
    connect(canvas_, &MapCanvas::stepAdded, this, [this](int) {
        syncEditorFromMapping();
        scheduleSave();
    });
    connect(canvas_, &MapCanvas::pickDone, this, [this] {
        syncEditorFromMapping();
        scheduleSave();
    });
    connect(delMap, &QPushButton::clicked, this, [this] {
        if (selected_ < 0 || selected_ >= static_cast<int>(profile_.mappings.size())) return;
        profile_.mappings.erase(profile_.mappings.begin() + selected_);
        selectMapping(-1);
        canvas_->update();
        scheduleSave();
    });
    connect(pickEnd_, &QPushButton::clicked, this, [this] { canvas_->setPick(MapCanvas::Pick::SwipeEnd); });
    connect(pickOrigin_, &QPushButton::clicked, this, [this] { canvas_->setPick(MapCanvas::Pick::Origin); });
    connect(recordMacro_, &QPushButton::toggled, this, [this](bool on) {
        if (on && selected_ >= 0 && selected_ < static_cast<int>(profile_.mappings.size())) {
            profile_.mappings[static_cast<size_t>(selected_)].steps.clear();
            canvas_->setPick(MapCanvas::Pick::MacroStep);
            recordMacro_->setText(tr("Dừng ghi"));
        } else {
            canvas_->setPick(MapCanvas::Pick::None);
            recordMacro_->setText(tr("Ghi macro"));
        }
        syncEditorFromMapping();
        canvas_->update();
    });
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
    connect(showHints_, &QCheckBox::toggled, c_, &AppController::setOverlayKeys);
    connect(c_, &AppController::overlayKeysChanged, showHints_, [this](bool on) {
        QSignalBlocker b(showHints_);
        showHints_->setChecked(on);
    });
    connect(hintOpacity_, &QSlider::valueChanged, c_, &AppController::setOverlayOpacity);

    for (QLineEdit* e : {label_, appHint_}) connect(e, &QLineEdit::textEdited, this, &KeyMappingPage::syncMappingFromEditor);
    connect(steps_, &QLineEdit::editingFinished, this, &KeyMappingPage::syncMappingFromEditor);
    connect(type_, &QComboBox::currentIndexChanged, this, &KeyMappingPage::syncMappingFromEditor);
    connect(landscape_, &QCheckBox::toggled, this, &KeyMappingPage::syncMappingFromEditor);
    for (auto* k : {key_, key2_, up_, down_, left_, right_, lockKey_})
        connect(k, &KeyCaptureButton::captured, this, &KeyMappingPage::syncMappingFromEditor);
    for (auto* cb : {invertY_, hold_, exitShooting_})
        connect(cb, &QCheckBox::toggled, this, &KeyMappingPage::syncMappingFromEditor);
    connect(mode_, &QComboBox::currentIndexChanged, this, &KeyMappingPage::syncMappingFromEditor);
    for (auto* s : {radius_, sens_, sensY_})
        connect(s, &QDoubleSpinBox::valueChanged, this, &KeyMappingPage::syncMappingFromEditor);
    for (auto* s : {duration_, interval_})
        connect(s, &QSpinBox::valueChanged, this, &KeyMappingPage::syncMappingFromEditor);
    // No save button: edits are written shortly after they happen.
    saveTimer_ = new QTimer(this);
    saveTimer_->setSingleShot(true);
    saveTimer_->setInterval(600);
    connect(saveTimer_, &QTimer::timeout, this, [this] {
        saveProfile();
        if (saved_) {
            saved_->setText(tr("✓ Đã lưu"));
            QTimer::singleShot(1800, saved_, [l = saved_] { l->clear(); });
        }
    });
    connect(canvas_, &MapCanvas::moved, this, [this](int) { scheduleSave(); });

    connect(bNew, &QPushButton::clicked, this, [this] {
        const QString name = QInputDialog::getText(this, tr("Profile mới"), tr("Tên profile (thường là tên game):"));
        if (name.trimmed().isEmpty()) return;
        mapping::Profile p;
        p.name = name.trimmed().toStdString();
        p.appHint = p.name;
        c_->keymaps().save(p);
        refreshList();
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
    bImp->setToolTip(tr("Nhập cấu hình phím của BlueStacks (.cfg), LDPlayer (.kmp), QtScrcpy hoặc easyMirror (.json). "
                        "Có thể kéo thả tệp vào trang này."));
    connect(bImp, &QPushButton::clicked, this, [this] { importProfile(); });
    connect(bExp, &QPushButton::clicked, this, [this] {
        if (profile_.name.empty()) return;
        const QString path = QFileDialog::getSaveFileName(this, tr("Xuất profile"),
                                                          QString::fromStdString(profile_.name) + ".json", "Key map (*.json)");
        if (!path.isEmpty()) c_->keymaps().exportFile(profile_, path);
    });
    connect(bRestore, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, tr("Khôi phục profile mẫu"),
                                  tr("Chép lại các profile game có sẵn? Profile mẫu bạn đã sửa sẽ bị ghi đè; profile "
                                     "bạn tự tạo với tên khác vẫn giữ nguyên.")) != QMessageBox::Yes)
            return;
        if (saveTimer_->isActive()) saveProfile();  // write pending edits first, then restore over them
        c_->keymaps().installSamples(c_->keymaps().samplesDir(), true);
        refreshList();
        c_->reloadActiveProfile();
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

void KeyMappingPage::addMapping(MappingType t, control::NormPoint p) {
    mapping::Mapping m;
    m.type = t;
    m.point = p;
    switch (t) {
        case MappingType::Joystick:
            m.label = "Di chuyển";
            m.up = hid::fromName("W");
            m.down = hid::fromName("S");
            m.left = hid::fromName("A");
            m.right = hid::fromName("D");
            m.radius = 0.12f;
            break;
        case MappingType::MouseLook:
            m.label = "Camera";
            m.radius = 0.15f;
            if (!profile_.lockKey) profile_.lockKey = hid::fromName("F1");
            break;
        case MappingType::FreeLook:
            m.label = "Nhìn tự do";
            m.key = hid::kLeftAlt;
            m.radius = 0.12f;
            break;
        case MappingType::SkillCast:
            m.label = "Kỹ năng";
            m.radius = 0.10f;
            m.origin = {0.5f, 0.5f};
            break;
        case MappingType::MoveToCursor:
            m.label = "Di chuyển theo chuột";
            m.key = hid::kMouseRight;
            m.radius = 0.12f;
            break;
        case MappingType::Zoom:
            m.label = "Zoom";
            m.key = hid::kWheelUp;
            m.key2 = hid::kWheelDown;
            m.point = {0.5f, 0.5f};
            m.radius = 0.15f;
            break;
        case MappingType::Swipe:
            m.point2 = {p.x, std::max(0.f, p.y - 0.25f)};
            break;
        case MappingType::Macro:
            m.label = "Macro";
            m.steps = {{p, 40, 80}};
            break;
        default: break;
    }
    profile_.mappings.push_back(m);
    canvas_->update();
    selectMapping(static_cast<int>(profile_.mappings.size()) - 1);
    scheduleSave();
}

double KeyMappingPage::targetAspect() const {
    if (auto* r = c_->video() ? c_->video()->renderer() : nullptr) {
        const RenderStats st = r->stats();
        if (st.videoWidth > 0 && st.videoHeight > 0)
            return static_cast<double>(std::max(st.videoWidth, st.videoHeight)) / std::min(st.videoWidth, st.videoHeight);
    }
    return 19.5 / 9.0;  // modern iPhones; older 16:9 models need no remapping anyway
}

void KeyMappingPage::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls() && e->mimeData()->urls().size() == 1 && e->mimeData()->urls().first().isLocalFile())
        e->acceptProposedAction();
}

void KeyMappingPage::dropEvent(QDropEvent* e) {
    const QString path = e->mimeData()->urls().first().toLocalFile();
    e->acceptProposedAction();
    // Leave the drop handler before showing dialogs.
    QMetaObject::invokeMethod(this, [this, path] { importProfile(path); }, Qt::QueuedConnection);
}

void KeyMappingPage::importProfile(QString path) {
    const QString title = tr("Nhập cấu hình phím");
    if (saveTimer_ && saveTimer_->isActive()) saveProfile();  // pending edits must not overwrite the import
    if (path.isEmpty())
        path = QFileDialog::getOpenFileName(
            this, title, {},
            tr("Cấu hình phím (*.cfg *.kmp *.json);;BlueStacks (*.cfg);;LDPlayer (*.kmp);;QtScrcpy / easyMirror (*.json);;"
               "Tất cả tệp (*)"));
    if (path.isEmpty()) return;

    const importer::Result r = importer::importFile(path, targetAspect());
    mapping::Profile p;
    QString summary;
    if (r.schemes.isEmpty()) {
        // Not an emulator file: maybe an easyMirror profile.
        QString err;
        auto own = c_->keymaps().importFile(path, &err);
        if (!own) {
            QMessageBox::warning(this, title, r.error.isEmpty() ? err : r.error);
            return;
        }
        p = *own;
        summary = tr("Đã nhập profile easyMirror \"%1\".").arg(QString::fromStdString(p.name));
    } else {
        int idx = std::clamp(r.selected, 0, static_cast<int>(r.schemes.size()) - 1);
        if (r.schemes.size() > 1) {
            QStringList items;
            for (const auto& s : r.schemes)
                items << tr("%1 (%2 điều khiển)").arg(QString::fromStdString(s.profile.name)).arg(s.converted);
            bool ok = false;
            const QString pick = QInputDialog::getItem(this, title,
                                                       tr("Tệp %1 có nhiều bộ phím (control scheme). Chọn bộ muốn dùng:")
                                                           .arg(r.format),
                                                       items, idx, false, &ok);
            if (!ok) return;
            idx = static_cast<int>(items.indexOf(pick));
            if (idx < 0) return;
        }
        const importer::Scheme& s = r.schemes[idx];
        if (s.converted == 0) {
            QMessageBox::warning(this, title,
                                 tr("Không chuyển được điều khiển nào từ tệp %1 này.\nBỏ qua: %2")
                                     .arg(r.format, s.skipped.join(", ")));
            return;
        }
        p = s.profile;
        QString name = QString::fromStdString(p.name);
        if (c_->keymaps().names().contains(name)) {
            const auto answer = QMessageBox::question(
                this, title, tr("Đã có profile \"%1\". Ghi đè?\n(Chọn No để lưu thành bản mới.)").arg(name),
                QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::No);
            if (answer == QMessageBox::Cancel) return;
            if (answer == QMessageBox::No) {
                const QString base = name;
                for (int n = 2; c_->keymaps().names().contains(name); ++n) name = QStringLiteral("%1 (%2)").arg(base).arg(n);
                p.name = name.toStdString();
            }
        }
        QString err;
        if (!c_->keymaps().save(p, &err)) {
            QMessageBox::warning(this, title, err);
            return;
        }
        summary = tr("Đã nhập %1 điều khiển từ %2 vào profile \"%3\".").arg(s.converted).arg(r.format, name);
        if (!s.skipped.isEmpty()) summary += "\n\n" + tr("Bỏ qua (iOS/easyMirror không hỗ trợ): %1").arg(s.skipped.join("; "));
        summary += "\n\n" + tr("Vị trí nút đã được đổi từ màn 16:9 của giả lập sang màn iPhone. Nếu lệch, bấm \"Lấy "
                                "khung hình\" khi đang mở game rồi kéo nút cho khớp.");
    }

    // Import and play: activate it and turn Key Mapping on.
    const QString name = QString::fromStdString(p.name);
    refreshList();
    auto items = list_->findItems(name, Qt::MatchExactly);
    if (!items.isEmpty()) list_->setCurrentItem(items.first());
    c_->activateProfile(name);
    if (!c_->settings().mappingEnabled) c_->setMappingEnabled(true);
    QString lock;
    if (p.lockKey) lock = tr(" Phím vào/thoát chế độ bắn: %1.").arg(QString::fromStdString(hid::name(p.lockKey)));
    QMessageBox::information(this, title, summary + "\n\n" + tr("Đã kích hoạt và bật Key Mapping — vào game chơi luôn.") + lock);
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
    if (saveTimer_ && saveTimer_->isActive()) saveProfile();  // keep edits of the profile we leave
    if (auto p = c_->keymaps().load(name)) {
        profile_ = *p;
        loading_ = true;
        appHint_->setText(QString::fromStdString(profile_.appHint));
        landscape_->setChecked(profile_.landscape);
        lockKey_->setCode(profile_.lockKey);
        loading_ = false;
        recordMacro_->setChecked(false);
        selectMapping(-1);
        canvas_->update();
    }
}

void KeyMappingPage::scheduleSave() {
    if (!profile_.name.empty() && saveTimer_) saveTimer_->start();
}

void KeyMappingPage::saveProfile() {
    if (saveTimer_) saveTimer_->stop();
    if (profile_.name.empty()) return;
    QString err;
    if (!c_->keymaps().save(profile_, &err)) QMessageBox::warning(this, tr("Lưu profile"), err);
    if (c_->settings().activeProfile == QString::fromStdString(profile_.name)) c_->reloadActiveProfile();
}

void KeyMappingPage::selectMapping(int index) {
    if (recordMacro_ && recordMacro_->isChecked() && index != selected_) recordMacro_->setChecked(false);
    selected_ = index;
    canvas_->setSelected(index);
    syncEditorFromMapping();
}

QString KeyMappingPage::stepsText(const mapping::Mapping& m) const {
    QStringList parts;
    for (const auto& st : m.steps)
        parts << QStringLiteral("%1,%2,%3,%4").arg(st.p.x, 0, 'f', 3).arg(st.p.y, 0, 'f', 3).arg(st.holdMs).arg(st.delayMs);
    return parts.join(QStringLiteral("; "));
}

void KeyMappingPage::parseSteps(const QString& text, mapping::Mapping& m) const {
    std::vector<mapping::MacroStep> steps;
    for (const QString& part : text.split(';', Qt::SkipEmptyParts)) {
        const QStringList f = part.trimmed().split(QRegularExpression(QStringLiteral("[,\\s]+")), Qt::SkipEmptyParts);
        if (f.size() < 2) continue;
        mapping::MacroStep st;
        st.p = {std::clamp(f[0].toFloat(), 0.f, 1.f), std::clamp(f[1].toFloat(), 0.f, 1.f)};
        if (f.size() > 2) st.holdMs = std::clamp(f[2].toInt(), 16, 5000);
        if (f.size() > 3) st.delayMs = std::clamp(f[3].toInt(), 0, 10000);
        steps.push_back(st);
    }
    m.steps = std::move(steps);
    if (!m.steps.empty()) m.point = m.steps.front().p;
}

void KeyMappingPage::updateFieldVisibility(MappingType t) {
    const bool joy = t == MappingType::Joystick;
    const bool hasRadius = joy || t == MappingType::MouseLook || t == MappingType::FreeLook ||
                           t == MappingType::SkillCast || t == MappingType::MoveToCursor || t == MappingType::Zoom;
    const bool hasSens = t == MappingType::MouseLook || t == MappingType::FreeLook;
    form_->setRowVisible(key_, !joy);
    form_->setRowVisible(key2_, t == MappingType::Zoom);
    for (auto* k : {up_, down_, left_, right_}) form_->setRowVisible(k, joy);
    form_->setRowVisible(radius_, hasRadius);
    form_->setRowVisible(sens_, hasSens);
    form_->setRowVisible(sensY_, hasSens);
    form_->setRowVisible(invertY_, hasSens);
    form_->setRowVisible(hold_, t == MappingType::MouseLook);
    form_->setRowVisible(duration_, t == MappingType::Swipe);
    form_->setRowVisible(interval_, t == MappingType::RepeatTap);
    form_->setRowVisible(steps_, t == MappingType::Macro);
    form_->setRowVisible(pickEnd_, t == MappingType::Swipe);
    form_->setRowVisible(pickOrigin_, t == MappingType::SkillCast || t == MappingType::MoveToCursor);
    form_->setRowVisible(recordMacro_, t == MappingType::Macro);
    const int idx = static_cast<int>(t);
    hint_->setText(idx >= 0 && idx < kTypeCount ? tr(kTypes[idx].help) : QString());
}

void KeyMappingPage::syncEditorFromMapping() {
    const bool has = selected_ >= 0 && selected_ < static_cast<int>(profile_.mappings.size());
    for (QWidget* w : std::initializer_list<QWidget*>{type_, label_, key_, key2_, up_, down_, left_, right_, radius_,
                                                       sens_, sensY_, invertY_, hold_, mode_, exitShooting_,
                                                       duration_, interval_, steps_, pickEnd_, pickOrigin_,
                                                       recordMacro_})
        w->setEnabled(has);
    if (!has) {
        updateFieldVisibility(MappingType::Tap);
        hint_->setText(tr("Chọn một điều khiển trên ảnh để sửa, hoặc \"+ Thêm điều khiển\". Nhấp đúp vào chỗ trống "
                          "để thêm nút chạm."));
        return;
    }
    loading_ = true;
    const auto& m = profile_.mappings[static_cast<size_t>(selected_)];
    type_->setCurrentIndex(static_cast<int>(m.type));
    label_->setText(QString::fromStdString(m.label));
    key_->setCode(m.key);
    key2_->setCode(m.key2);
    up_->setCode(m.up);
    down_->setCode(m.down);
    left_->setCode(m.left);
    right_->setCode(m.right);
    radius_->setValue(m.radius);
    sens_->setValue(m.sensitivity);
    sensY_->setValue(m.sensitivityY);
    invertY_->setChecked(m.invertY);
    hold_->setChecked(m.hold);
    mode_->setCurrentIndex(static_cast<int>(m.mode));
    exitShooting_->setChecked(m.exitShooting);
    duration_->setValue(m.durationMs);
    interval_->setValue(m.intervalMs);
    steps_->setText(stepsText(m));
    updateFieldVisibility(m.type);
    loading_ = false;
}

void KeyMappingPage::syncMappingFromEditor() {
    if (loading_) return;
    scheduleSave();
    profile_.appHint = appHint_->text().toStdString();
    profile_.landscape = landscape_->isChecked();
    profile_.lockKey = lockKey_->code();
    if (selected_ < 0 || selected_ >= static_cast<int>(profile_.mappings.size())) {
        canvas_->update();
        return;
    }
    auto& m = profile_.mappings[static_cast<size_t>(selected_)];
    const auto newType = static_cast<MappingType>(std::clamp(type_->currentIndex(), 0, kTypeCount - 1));
    const bool typeChanged = newType != m.type;
    m.type = newType;
    m.label = label_->text().toStdString();
    m.key = key_->code();
    m.key2 = key2_->code();
    m.up = up_->code();
    m.down = down_->code();
    m.left = left_->code();
    m.right = right_->code();
    m.radius = static_cast<float>(radius_->value());
    m.sensitivity = static_cast<float>(sens_->value());
    m.sensitivityY = static_cast<float>(sensY_->value());
    m.invertY = invertY_->isChecked();
    m.hold = hold_->isChecked();
    m.mode = static_cast<mapping::MappingMode>(std::clamp(mode_->currentIndex(), 0, 2));
    m.exitShooting = exitShooting_->isChecked();
    m.durationMs = duration_->value();
    m.intervalMs = interval_->value();
    if (m.type == MappingType::Macro && !(canvas_->pick() == MapCanvas::Pick::MacroStep)) parseSteps(steps_->text(), m);
    if (typeChanged) syncEditorFromMapping();
    canvas_->update();
}

}  // namespace pcm::ui

#include "KeyMappingPage.moc"
