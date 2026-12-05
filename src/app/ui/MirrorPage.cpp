#include <QAbstractButton>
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
QToolButton* tool(Glyph g, const QString& tip, QWidget* parent) {
    auto* b = new QToolButton(parent);
    b->setIcon(glyphIcon(g));
    b->setIconSize(QSize(18, 18));
    b->setToolTip(tip);
    b->setAutoRaise(true);
    return b;
}
}  // namespace

MirrorPage::MirrorPage(AppController* c, QWidget* parent) : QWidget(parent), c_(c) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    strip_ = new QWidget;
    strip_->setObjectName("sidebar");
    auto* s = new QHBoxLayout(strip_);
    s->setContentsMargins(10, 6, 10, 6);
    s->setSpacing(6);

    startBtn_ = new QPushButton(tr("Bắt đầu"));
    startBtn_->setObjectName("primary");
    connect(startBtn_, &QPushButton::clicked, c_, &AppController::toggleMirroring);
    s->addWidget(startBtn_);

    auto* rotate = tool(Glyph::Rotate, tr("Xoay 90°"), strip_);
    connect(rotate, &QToolButton::clicked, c_, &AppController::rotate);
    auto* full = tool(Glyph::FullScreen, tr("Toàn màn hình (F11)"), strip_);
    connect(full, &QToolButton::clicked, this, &MirrorPage::fullscreenRequested);
    auto* shot = tool(Glyph::Camera, tr("Chụp màn hình (Ctrl+Alt+S)"), strip_);
    connect(shot, &QToolButton::clicked, c_, &AppController::screenshot);
    auto* text = tool(Glyph::Text, tr("Gửi văn bản (Ctrl+Alt+T)"), strip_);
    connect(text, &QToolButton::clicked, this, &MirrorPage::sendTextRequested);
    for (auto* b : {rotate, full, shot, text}) s->addWidget(b);

    auto* home = tool(Glyph::Home, tr("Home (Ctrl+Alt+H)"), strip_);
    connect(home, &QToolButton::clicked, this, [this] { c_->systemAction(control::SystemAction::Home); });
    auto* apps = tool(Glyph::Apps, tr("Trình chuyển ứng dụng"), strip_);
    connect(apps, &QToolButton::clicked, this, [this] { c_->systemAction(control::SystemAction::AppSwitcher); });
    auto* back = tool(Glyph::Back, tr("Quay lại (vuốt từ mép trái)"), strip_);
    connect(back, &QToolButton::clicked, this, [this] { c_->systemAction(control::SystemAction::Back); });
    s->addSpacing(8);
    for (auto* b : {home, apps, back}) s->addWidget(b);
    s->addSpacing(8);

    gamingBtn_ = new QPushButton(glyphIcon(Glyph::Game), tr("Gaming Mode"));
    gamingBtn_->setCheckable(true);
    gamingBtn_->setChecked(c_->gamingMode());
    connect(gamingBtn_, &QPushButton::toggled, c_, &AppController::setGamingMode);
    lockBtn_ = new QPushButton(glyphIcon(Glyph::Lock), tr("Khóa chuột"));
    lockBtn_->setCheckable(true);
    lockBtn_->setToolTip(tr("Bắt chuột cho camera trong game. Thoát: Ctrl+Alt"));
    connect(lockBtn_, &QPushButton::toggled, c_, &AppController::setMouseLock);
    mapBtn_ = new QPushButton(glyphIcon(Glyph::Keyboard), tr("Key Mapping"));
    mapBtn_->setCheckable(true);
    mapBtn_->setChecked(c_->settings().mappingEnabled);
    mapBtn_->setToolTip(tr("Bật/tắt Key Mapping (Ctrl+Alt+K)"));
    connect(mapBtn_, &QPushButton::toggled, c_, &AppController::setMappingEnabled);
    profiles_ = new QComboBox;
    profiles_->setMinimumWidth(160);
    profiles_->setToolTip(tr("Profile phím cho game đang chơi"));
    connect(profiles_, &QComboBox::textActivated, c_, &AppController::activateProfile);
    hintsBtn_ = new QPushButton(tr("Hiện phím"));
    hintsBtn_->setCheckable(true);
    hintsBtn_->setChecked(c_->settings().overlayKeys);
    hintsBtn_->setToolTip(tr("Hiện chữ phím đè lên màn hình game, như giả lập (Ctrl+Alt+O)"));
    connect(hintsBtn_, &QPushButton::toggled, c_, &AppController::setOverlayKeys);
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

    hint_ = mutedLabel(tr("Mở PCM Companion trên iPhone → Bắt đầu phát. Hình sẽ xuất hiện ở đây."));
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
        startBtn_->setText(on ? tr("Dừng") : tr("Bắt đầu"));
    });
    connect(c_, &AppController::streamStateChanged, this, [this](const QString& t, bool streaming) {
        hint_->setVisible(!streaming);
        hint_->setText(t);
    });
    connect(c_, &AppController::gamingModeChanged, gamingBtn_, &QPushButton::setChecked);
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
