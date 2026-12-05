#include <QAbstractButton>
#include <QFrame>
#include <QStyle>
#include <QHBoxLayout>
#include <QShowEvent>
#include <QToolButton>

#include "AppController.h"
#include "Pages.h"
#include "Theme.h"
#include "Widgets.h"
#include "render/VideoWidget.h"

namespace pcm::ui {

namespace {
QString tip(const QString& name, const QString& keys, const QString& what) {
    QString t = QStringLiteral("<b>%1</b>").arg(name.toHtmlEscaped());
    if (!keys.isEmpty()) t += QStringLiteral(" &nbsp;<span style='color:gray'>%1</span>").arg(keys.toHtmlEscaped());
    if (!what.isEmpty()) t += QStringLiteral("<br>%1").arg(what.toHtmlEscaped());
    return t;
}
}  // namespace

MirrorPage::MirrorPage(AppController* c, QWidget* parent) : QWidget(parent), c_(c) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    strip_ = new QWidget;
    strip_->setObjectName("mirrorBar");
    auto* s = new QHBoxLayout(strip_);
    s->setContentsMargins(10, 5, 10, 5);
    s->setSpacing(4);

    // Icon-only toolbar: hover a button to see what it does and its shortcut.
    auto tool = [this](Glyph g, const QString& tooltip, bool checkable = false) {
        auto* b = new QToolButton(strip_);
        b->setIconSize(QSize(18, 18));
        b->setToolTip(tooltip);
        b->setCheckable(checkable);
        b->setAutoRaise(true);
        icons_.append(qMakePair(b, static_cast<int>(g)));
        return b;
    };
    auto separator = [this, s] {
        auto* line = new QFrame(strip_);
        line->setObjectName("barSep");
        line->setFixedSize(1, 20);
        s->addSpacing(4);
        s->addWidget(line, 0, Qt::AlignVCenter);
        s->addSpacing(4);
    };

    startBtn_ = new QToolButton(strip_);
    startBtn_->setObjectName("primary");
    startBtn_->setIconSize(QSize(18, 18));
    startBtn_->setToolTip(tip(tr("Bắt đầu phản chiếu"), {}, tr("Nhận hình từ app easyMirror trên iPhone.")));
    connect(startBtn_, &QToolButton::clicked, c_, &AppController::toggleMirroring);
    s->addWidget(startBtn_);
    separator();

    auto* rotate = tool(Glyph::Rotate, tip(tr("Xoay 90°"), {}, tr("Xoay hình khi iPhone không tự xoay.")));
    connect(rotate, &QToolButton::clicked, c_, &AppController::rotate);
    auto* full = tool(Glyph::FullScreen, tip(tr("Toàn màn hình"), QStringLiteral("F11"), tr("Thoát: F11 hoặc Ctrl+Alt+F.")));
    connect(full, &QToolButton::clicked, this, &MirrorPage::fullscreenRequested);
    auto* shot = tool(Glyph::Camera, tip(tr("Chụp màn hình"), QStringLiteral("Ctrl+Alt+S"), tr("Lưu ảnh PNG vào thư mục Ảnh.")));
    connect(shot, &QToolButton::clicked, c_, &AppController::screenshot);
    auto* text = tool(Glyph::Text, tip(tr("Gửi văn bản"), QStringLiteral("Ctrl+Alt+T"),
                                       tr("Gõ tiếng Việt, emoji trên PC rồi gửi vào ô nhập đang chọn trên iPhone.")));
    connect(text, &QToolButton::clicked, this, &MirrorPage::sendTextRequested);
    for (auto* b : {rotate, full, shot, text}) s->addWidget(b);
    separator();

    auto* home = tool(Glyph::Home, tip(tr("Màn hình chính (Home)"), QStringLiteral("Ctrl+Alt+H"), {}));
    connect(home, &QToolButton::clicked, this, [this] { c_->systemAction(control::SystemAction::Home); });
    auto* apps = tool(Glyph::Apps, tip(tr("Trình chuyển ứng dụng"), {}, {}));
    connect(apps, &QToolButton::clicked, this, [this] { c_->systemAction(control::SystemAction::AppSwitcher); });
    auto* back = tool(Glyph::Back, tip(tr("Quay lại"), {}, tr("Vuốt từ mép trái màn hình iPhone.")));
    connect(back, &QToolButton::clicked, this, [this] { c_->systemAction(control::SystemAction::Back); });
    for (auto* b : {home, apps, back}) s->addWidget(b);
    separator();

    gamingBtn_ = tool(Glyph::Speed,
                      tip(tr("Gaming Mode"), QStringLiteral("Ctrl+Alt+G"),
                          tr("Độ trễ thấp nhất: hàng đợi 1 khung hình, cho phép tearing, ưu tiên CPU cho easyMirror.")),
                      true);
    gamingBtn_->setChecked(c_->gamingMode());
    connect(gamingBtn_, &QToolButton::toggled, c_, &AppController::setGamingMode);
    lockBtn_ = tool(Glyph::Lock,
                    tip(tr("Khóa chuột — chế độ bắn"), QStringLiteral("Ctrl+Alt+M"),
                        tr("Chuột điều khiển camera/ngắm trong game. Phím chế độ bắn của profile (thường F1) cũng bật/tắt. "
                           "Thoát nhanh: Ctrl+Alt.")),
                    true);
    connect(lockBtn_, &QToolButton::toggled, c_, &AppController::setMouseLock);
    mapBtn_ = tool(Glyph::Game,
                   tip(tr("Key Mapping"), QStringLiteral("Ctrl+Alt+K"),
                       tr("Bật/tắt phím game của profile đang chọn bên cạnh.")),
                   true);
    mapBtn_->setChecked(c_->settings().mappingEnabled);
    connect(mapBtn_, &QToolButton::toggled, c_, &AppController::setMappingEnabled);
    profiles_ = new QComboBox;
    profiles_->setMinimumWidth(150);
    profiles_->setMaximumWidth(240);
    profiles_->setToolTip(tip(tr("Profile phím"), {}, tr("Profile của game đang chơi. Sửa hoặc nhập từ giả lập ở trang Key Mapping.")));
    connect(profiles_, &QComboBox::textActivated, c_, &AppController::activateProfile);
    hintsBtn_ = tool(Glyph::Tag,
                     tip(tr("Hiện phím trên màn hình"), QStringLiteral("Ctrl+Alt+O"),
                         tr("Chữ phím đè lên nút game, như giả lập.")),
                     true);
    hintsBtn_->setChecked(c_->settings().overlayKeys);
    connect(hintsBtn_, &QToolButton::toggled, c_, &AppController::setOverlayKeys);
    connect(c_, &AppController::overlayKeysChanged, hintsBtn_, [this](bool on) {
        QSignalBlocker blk(hintsBtn_);
        hintsBtn_->setChecked(on);
    });
    for (QWidget* w : std::initializer_list<QWidget*>{gamingBtn_, lockBtn_, mapBtn_, profiles_, hintsBtn_})
        s->addWidget(w);
    s->addStretch();
    overlay_ = mutedLabel({});
    overlay_->setWordWrap(false);
    s->addWidget(overlay_);
    root->addWidget(strip_);
    retheme();

    hint_ = mutedLabel(tr("Mở easyMirror trên iPhone → Bắt đầu phát. Hình sẽ xuất hiện ở đây."));
    hint_->setAlignment(Qt::AlignCenter);
    hint_->setContentsMargins(8, 6, 8, 6);
    root->addWidget(hint_);

    video_ = new VideoWidget(this);
    root->addWidget(video_, 1);
    if (!video_->renderer()) hint_->setText(tr("Không khởi tạo được Direct3D 11: %1").arg(video_->rendererError()));

    // Toolbar controls never keep the keyboard: every key must reach the iPhone,
    // also right after a toolbar click or when switching back from another app.
    for (QWidget* w : strip_->findChildren<QWidget*>()) w->setFocusPolicy(Qt::NoFocus);
    for (QAbstractButton* b : strip_->findChildren<QAbstractButton*>())
        connect(b, &QAbstractButton::clicked, this, [this] { focusVideo(); });
    connect(profiles_, &QComboBox::textActivated, this, [this] { focusVideo(); });

    connect(c_, &AppController::mirroringChanged, this, [this](bool on) {
        startBtn_->setProperty("stop", on);
        startBtn_->setToolTip(on ? tip(tr("Dừng phản chiếu"), {}, {})
                                 : tip(tr("Bắt đầu phản chiếu"), {}, tr("Nhận hình từ app easyMirror trên iPhone.")));
        startBtn_->setIcon(glyphIcon(on ? Glyph::Stop : Glyph::Play, Qt::white));
        startBtn_->style()->unpolish(startBtn_);
        startBtn_->style()->polish(startBtn_);
    });
    connect(c_, &AppController::streamStateChanged, this, [this](const QString& t, bool streaming) {
        hint_->setVisible(!streaming);
        hint_->setText(t);
    });
    connect(c_, &AppController::gamingModeChanged, gamingBtn_, &QAbstractButton::setChecked);
    connect(video_, &VideoWidget::mouseLockChanged, lockBtn_, [this](bool on) {
        QSignalBlocker blk(lockBtn_);
        lockBtn_->setChecked(on);
    });
    connect(c_, &AppController::mappingChanged, this, [this](bool on, const QString& profile) {
        QSignalBlocker b1(mapBtn_);
        mapBtn_->setChecked(on);
        refreshProfiles();
        profiles_->setCurrentText(profile);
    });
    connect(c_->perf(), &PerfMonitor::updated, this, [this](const PerfSnapshot& p) {
        if (!c_->settings().showOverlayStats || p.presentFps <= 0) {
            overlay_->clear();
            return;
        }
        QString t = QStringLiteral("%1 FPS • %2 Mb/s").arg(p.presentFps, 0, 'f', 0).arg(p.bitrateMbps, 0, 'f', 1);
        if (p.clockValid) t += QStringLiteral(" • %1 ms").arg(p.glassMs, 0, 'f', 0);
        t += p.hardwareDecode ? QStringLiteral(" • GPU") : QStringLiteral(" • CPU");
        overlay_->setText(t);
    });
    refreshProfiles();
}

void MirrorPage::retheme() {
    for (const auto& [b, g] : icons_)
        b->setIcon(b->isCheckable() ? glyphToggleIcon(static_cast<Glyph>(g)) : glyphIcon(static_cast<Glyph>(g)));
    const bool on = startBtn_->property("stop").toBool();
    startBtn_->setIcon(glyphIcon(on ? Glyph::Stop : Glyph::Play, Qt::white));
}

void MirrorPage::focusVideo() {
    if (video_ && isVisible()) video_->setFocus(Qt::OtherFocusReason);
}

void MirrorPage::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    focusVideo();
}

void MirrorPage::refreshProfiles() {
    const QString current = c_->settings().activeProfile;
    QSignalBlocker b(profiles_);
    profiles_->clear();
    profiles_->addItems(c_->keymaps().names());
    profiles_->setCurrentText(current);
}

}  // namespace pcm::ui
