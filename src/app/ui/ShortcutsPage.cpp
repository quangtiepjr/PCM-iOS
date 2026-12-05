// "Phím tắt": every easyMirror shortcut grouped by what it is for, plus the
// keys of the game profile that is active right now.
#include <QCoreApplication>
#include <QGridLayout>
#include <QShowEvent>

#include "AppController.h"
#include "Pages.h"
#include "Widgets.h"
#include "mapping/KeyMapStore.h"

namespace pcm::ui {

namespace {
struct Entry {
    const char* keys;  // "A+B" pressed together, "X | Y" alternatives
    const char* what;
};

void addSection(QVBoxLayout* root, const QString& title, const QString& note, std::initializer_list<Entry> entries) {
    QVBoxLayout* b = nullptr;
    root->addWidget(makeCard(title, &b));
    if (!note.isEmpty()) b->addWidget(mutedLabel(note));
    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(18);
    grid->setVerticalSpacing(8);
    grid->setColumnMinimumWidth(0, 230);
    grid->setColumnStretch(1, 1);
    int row = 0;
    for (const Entry& e : entries) {
        grid->addWidget(keyCaps(QCoreApplication::translate("ShortcutsPage", e.keys)), row, 0, Qt::AlignLeft | Qt::AlignVCenter);
        auto* l = new QLabel(QCoreApplication::translate("ShortcutsPage", e.what));
        l->setWordWrap(true);
        grid->addWidget(l, row, 1);
        ++row;
    }
    b->addLayout(grid);
}

QString keyName(hid::InputCode c) { return QString::fromStdString(hid::shortName(c)); }

QString modeNote(const mapping::Mapping& m) {
    QString n;
    if (m.mode == mapping::MappingMode::ShootingOnly) n = QCoreApplication::translate("ShortcutsPage", "khi khóa chuột");
    if (m.mode == mapping::MappingMode::CursorOnly) n = QCoreApplication::translate("ShortcutsPage", "khi chuột tự do");
    if (m.exitShooting) {
        if (!n.isEmpty()) n += QStringLiteral(", ");
        n += QCoreApplication::translate("ShortcutsPage", "tự thoát chế độ bắn");
    }
    return n.isEmpty() ? n : QStringLiteral(" (%1)").arg(n);
}
}  // namespace

ShortcutsPage::ShortcutsPage(AppController* c, QWidget* parent) : QWidget(parent), c_(c) {
    auto* content = new QWidget;
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(28, 24, 28, 24);
    root->setSpacing(14);
    root->addWidget(pageTitle(tr("Phím tắt")));
    root->addWidget(mutedLabel(tr("Phím tắt dùng được khi cửa sổ easyMirror đang được chọn. Các tổ hợp Ctrl+Alt không bao giờ "
                                  "được gửi sang iPhone, nên không đụng phím của game.")));

    addSection(root, tr("Cửa sổ phản chiếu"), {},
               {
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "F11 | Ctrl+Alt+F"), QT_TRANSLATE_NOOP("ShortcutsPage", "Bật/tắt toàn màn hình")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Ctrl+Alt+G"),
                    QT_TRANSLATE_NOOP("ShortcutsPage", "Bật/tắt Gaming Mode (độ trễ thấp nhất)")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Ctrl+Alt+S"),
                    QT_TRANSLATE_NOOP("ShortcutsPage", "Chụp màn hình iPhone (lưu PNG vào thư mục Ảnh)")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Ctrl+Alt+O"),
                    QT_TRANSLATE_NOOP("ShortcutsPage", "Hiện/ẩn chữ phím đè lên màn hình game")},
               });

    addSection(root, tr("Điều khiển iPhone"), tr("Cần một phương thức điều khiển (trang Bàn phím & chuột)."),
               {
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Ctrl+Alt+H"), QT_TRANSLATE_NOOP("ShortcutsPage", "Về màn hình chính (Home)")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Ctrl+Alt+T"),
                    QT_TRANSLATE_NOOP("ShortcutsPage", "Gửi văn bản: gõ tiếng Việt, emoji trên PC rồi gửi vào ô nhập trên iPhone")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Ctrl+C | Ctrl+V | Ctrl+A | Ctrl+Z"),
                    QT_TRANSLATE_NOOP("ShortcutsPage", "Thành ⌘ Command trên iPhone: sao chép, dán, chọn hết, hoàn tác "
                                                       "(tùy chọn \"Dùng Ctrl như ⌘\")")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Chuột trái"), QT_TRANSLATE_NOOP("ShortcutsPage", "Chạm")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Chuột phải"),
                    QT_TRANSLATE_NOOP("ShortcutsPage", "Nhấn giữ / Quay lại / Home — chọn trong trang Bàn phím & chuột")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Lăn chuột"), QT_TRANSLATE_NOOP("ShortcutsPage", "Cuộn trang")},
               });

    addSection(root, tr("Chơi game — Key Mapping"),
               tr("Phím trong game do profile quyết định (sửa ở trang Key Mapping). Dưới đây là cách bố trí mặc định của "
                  "các profile có sẵn, giống BlueStacks."),
               {
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Ctrl+Alt+K"), QT_TRANSLATE_NOOP("ShortcutsPage", "Bật/tắt Key Mapping")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "F1"),
                    QT_TRANSLATE_NOOP("ShortcutsPage", "Vào/thoát chế độ bắn (khóa chuột để ngắm), như BlueStacks")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Ctrl+Alt+M"),
                    QT_TRANSLATE_NOOP("ShortcutsPage", "Khóa/mở khóa chuột bằng tay (cùng tác dụng nút ổ khóa)")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Ctrl+Alt"), QT_TRANSLATE_NOOP("ShortcutsPage", "Thoát khóa chuột ngay lập tức")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "W+A+S+D"), QT_TRANSLATE_NOOP("ShortcutsPage", "Di chuyển (joystick)")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Chuột trái"),
                    QT_TRANSLATE_NOOP("ShortcutsPage", "Bắn (khi khóa chuột); bấm menu, nút (khi chuột tự do)")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Chuột phải"),
                    QT_TRANSLATE_NOOP("ShortcutsPage", "Ngắm/scope (khi khóa chuột); giữ và rê để xoay camera (khi chuột tự do)")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Alt"),
                    QT_TRANSLATE_NOOP("ShortcutsPage", "Giữ để nhìn tự do (quan sát mà không đổi hướng chạy)")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Tab | M | Esc"),
                    QT_TRANSLATE_NOOP("ShortcutsPage", "Ba lô, bản đồ, menu — tự thoát chế độ bắn để dùng con trỏ")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Lăn chuột"),
                    QT_TRANSLATE_NOOP("ShortcutsPage", "Zoom hoặc đổi vũ khí (tùy profile)")},
               });

    addSection(root, tr("Trang Key Mapping"), {},
               {
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Kéo thả tệp"),
                    QT_TRANSLATE_NOOP("ShortcutsPage", "Nhập cấu hình phím BlueStacks (.cfg), LDPlayer (.kmp), QtScrcpy (.json) "
                                                       "và chơi luôn")},
                   {QT_TRANSLATE_NOOP("ShortcutsPage", "Kéo nút"),
                    QT_TRANSLATE_NOOP("ShortcutsPage", "Dời vị trí điều khiển trên ảnh chụp màn hình game")},
               });

    QVBoxLayout* b = nullptr;
    root->addWidget(makeCard(tr("Phím của profile đang dùng"), &b));
    profileBody_ = b;
    refreshProfileKeys();
    root->addStretch();

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(makePage(content));

    connect(c_, &AppController::mappingChanged, this, [this] {
        if (isVisible()) refreshProfileKeys();
    });
}

void ShortcutsPage::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    refreshProfileKeys();
}

void ShortcutsPage::refreshProfileKeys() {
    if (!profileBody_) return;
    delete profileKeys_;
    profileKeys_ = new QWidget;
    auto* v = new QVBoxLayout(profileKeys_);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(8);
    profileBody_->addWidget(profileKeys_);

    const QString name = c_->settings().activeProfile;
    const auto profile = name.isEmpty() ? std::nullopt : c_->keymaps().load(name);
    if (!profile) {
        v->addWidget(mutedLabel(tr("Chưa chọn profile. Vào trang Key Mapping, chọn game rồi bấm \"Kích hoạt\".")));
        return;
    }
    v->addWidget(mutedLabel(tr("%1 — Key Mapping đang %2.")
                                .arg(name, c_->settings().mappingEnabled ? tr("bật") : tr("tắt (Ctrl+Alt+K để bật)"))));
    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(18);
    grid->setVerticalSpacing(6);
    grid->setColumnMinimumWidth(0, 230);
    grid->setColumnStretch(1, 1);
    int row = 0;
    auto add = [&](const QString& keys, const QString& what) {
        grid->addWidget(keyCaps(keys), row, 0, Qt::AlignLeft | Qt::AlignVCenter);
        auto* l = new QLabel(what);
        l->setWordWrap(true);
        grid->addWidget(l, row, 1);
        ++row;
    };
    if (profile->lockKey) add(keyName(profile->lockKey), tr("Vào/thoát chế độ bắn (khóa chuột)"));
    for (const auto& m : profile->mappings) {
        const QString label = QString::fromStdString(m.label);
        using mapping::MappingType;
        switch (m.type) {
            case MappingType::Joystick: {
                QStringList k;
                for (auto code : {m.up, m.left, m.down, m.right})
                    if (code) k << keyName(code);
                if (!k.isEmpty()) add(k.join(QLatin1Char('+')), label.isEmpty() ? tr("Di chuyển") : label);
                break;
            }
            case MappingType::MouseLook:
                if (m.key) add(keyName(m.key), (label.isEmpty() ? tr("Camera") : label) + (m.hold ? tr(" — giữ và rê chuột") : tr(" — bật/tắt")) + modeNote(m));
                else add(tr("Chuột"), (label.isEmpty() ? tr("Ngắm / camera") : label) + tr(" (khi khóa chuột)"));
                break;
            case MappingType::Zoom: {
                QStringList k;
                if (m.key) k << keyName(m.key);
                if (m.key2) k << keyName(m.key2);
                if (!k.isEmpty()) add(k.join(QStringLiteral(" | ")), label.isEmpty() ? tr("Zoom") : label);
                break;
            }
            default:
                if (m.key) add(keyName(m.key), (label.isEmpty() ? QString::fromLatin1(mapping::toString(m.type)) : label) + modeNote(m));
                break;
        }
    }
    v->addLayout(grid);
    if (row == 0) v->addWidget(mutedLabel(tr("Profile này chưa có phím nào.")));
}

}  // namespace pcm::ui
