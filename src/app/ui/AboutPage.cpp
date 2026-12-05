// About & Credits page.
#include <QApplication>
#include <QDesktopServices>
#include <QFile>
#include <QHBoxLayout>
#include <QIcon>
#include <QUrl>

#include "Pages.h"
#include "Theme.h"
#include "Widgets.h"

namespace pcm::ui {

namespace {
constexpr const char* kAuthorGitHub = "https://github.com/quangtiepjr";
constexpr const char* kRepo = "https://github.com/quangtiepjr/PCM-iOS";
constexpr const char* kClaude = "https://claude.ai";

QLabel* linkLabel(const QString& html) {
    auto* l = new QLabel(html);
    l->setTextFormat(Qt::RichText);
    l->setTextInteractionFlags(Qt::TextBrowserInteraction);
    l->setOpenExternalLinks(true);
    l->setWordWrap(true);
    return l;
}

QString a(const QString& url, const QString& text) {
    return QStringLiteral("<a href=\"%1\">%2</a>").arg(url.toHtmlEscaped(), text.toHtmlEscaped());
}
}  // namespace

AboutPage::AboutPage(QWidget* parent) : QWidget(parent) {
    auto* content = new QWidget;
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(28, 24, 28, 24);
    root->setSpacing(14);
    root->addWidget(pageTitle(tr("Giới thiệu & Credits")));

    QVBoxLayout* b = nullptr;
    auto* app = makeCard(tr("easyMirror"), &b);
    auto* head = new QHBoxLayout;
    head->setSpacing(14);
    auto* logo = new QLabel;
    logo->setPixmap(QIcon(QStringLiteral(":/branding/logo.png")).pixmap(QSize(64, 64)));
    logo->setFixedSize(64, 64);
    auto* name = new QLabel(tr("easyMirror %1 — iPhone trên màn hình PC").arg(QApplication::applicationVersion()));
    QFont f = name->font();
    f.setPointSizeF(f.pointSizeF() * 1.25);
    f.setBold(true);
    name->setFont(f);
    head->addWidget(logo);
    head->addWidget(name, 1);
    b->addLayout(head);
    b->addWidget(mutedLabel(tr("Phản chiếu và điều khiển iPhone trên Windows qua cáp USB, kèm Key Mapping cho game. "
                               "Không thu thập dữ liệu, không gửi gì ra Internet.")));
    b->addWidget(linkLabel(tr("Mã nguồn: %1").arg(a(kRepo, QStringLiteral("github.com/quangtiepjr/PCM-iOS")))));
    root->addWidget(app);

    auto* credits = makeCard(tr("Credits"), &b);
    auto* author = linkLabel(tr("<b>Tác giả:</b> quangtiepjr — %1").arg(a(kAuthorGitHub, QStringLiteral("github.com/quangtiepjr"))));
    b->addWidget(author);
    b->addWidget(linkLabel(tr("<b>Phát triển cùng Claude AI</b> (Anthropic) — %1. Claude cùng thiết kế kiến trúc, viết "
                              "mã nguồn, firmware, ứng dụng easyMirror, hệ thống build và tài liệu của dự án.")
                               .arg(a(kClaude, QStringLiteral("claude.ai")))));
    auto* quote = mutedLabel(tr("“Nếu không có Claude AI, tôi đã không thể hoàn thành dự án này.” — quangtiepjr"));
    QFont qf = quote->font();
    qf.setItalic(true);
    quote->setFont(qf);
    b->addWidget(quote);
    auto* row = new QHBoxLayout;
    auto* gh = new QPushButton(tr("GitHub của tác giả"));
    auto* repo = new QPushButton(tr("Trang dự án"));
    connect(gh, &QPushButton::clicked, this, [] { QDesktopServices::openUrl(QUrl(QString::fromLatin1(kAuthorGitHub))); });
    connect(repo, &QPushButton::clicked, this, [] { QDesktopServices::openUrl(QUrl(QString::fromLatin1(kRepo))); });
    row->addWidget(gh);
    row->addWidget(repo);
    row->addStretch();
    b->addLayout(row);
    root->addWidget(credits);

    auto* oss = makeCard(tr("Thành phần mã nguồn mở"), &b);
    const struct {
        const char* name;
        const char* license;
        const char* url;
    } parts[] = {
        {"Qt 6", "LGPL-3.0", "https://www.qt.io"},
        {"FFmpeg (libavcodec, libavutil)", "LGPL-2.1+", "https://ffmpeg.org"},
        {"libimobiledevice, libusbmuxd, libplist", "LGPL-2.1", "https://libimobiledevice.org"},
        {"OpenSSL", "Apache-2.0", "https://openssl.org"},
        {"spdlog / fmt", "MIT", "https://github.com/gabime/spdlog"},
        {"NimBLE-Arduino (firmware ESP32-S3)", "Apache-2.0", "https://github.com/h2zero/NimBLE-Arduino"},
    };
    for (const auto& p : parts)
        b->addWidget(linkLabel(QStringLiteral("%1 — %2 — %3")
                                   .arg(a(QString::fromLatin1(p.url), QString::fromUtf8(p.name)),
                                        QString::fromLatin1(p.license), QString::fromLatin1(p.url).toHtmlEscaped())));
    b->addWidget(mutedLabel(tr("Chi tiết giấy phép: THIRD_PARTY_NOTICES.md trong thư mục cài đặt. easyMirror phát hành "
                               "theo giấy phép MIT. iPhone, iOS, AssistiveTouch là thương hiệu của Apple Inc.; easyMirror "
                               "không liên kết với Apple.")));
    root->addWidget(oss);
    root->addStretch();

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(makePage(content));
}

}  // namespace pcm::ui
