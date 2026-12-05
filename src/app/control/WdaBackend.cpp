#include "WdaBackend.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <limits>

#include "core/HidUsage.h"
#include "core/Log.h"
#include "transport/Transport.h"

namespace pcm {

namespace {
constexpr const char* kLog = "wda";

std::string json(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString(); }

// US layout, enough for direct typing; anything else goes through typeText().
QChar charForUsage(uint8_t u, bool shift) {
    if (u >= 0x04 && u <= 0x1D) {
        const char c = static_cast<char>('a' + (u - 0x04));
        return QChar(shift ? static_cast<char>(c - 32) : c);
    }
    static const char* digits = "1234567890";
    static const char* shifted = "!@#$%^&*()";
    if (u >= 0x1E && u <= 0x27) return QChar(shift ? shifted[u - 0x1E] : digits[u - 0x1E]);
    switch (u) {
        case 0x28: return QChar('\n');
        case 0x2A: return QChar('\b');
        case 0x2B: return QChar('\t');
        case 0x2C: return QChar(' ');
        case 0x2D: return QChar(shift ? '_' : '-');
        case 0x2E: return QChar(shift ? '+' : '=');
        case 0x2F: return QChar(shift ? '{' : '[');
        case 0x30: return QChar(shift ? '}' : ']');
        case 0x31: return QChar(shift ? '|' : '\\');
        case 0x33: return QChar(shift ? ':' : ';');
        case 0x34: return QChar(shift ? '"' : '\'');
        case 0x35: return QChar(shift ? '~' : '`');
        case 0x36: return QChar(shift ? '<' : ',');
        case 0x37: return QChar(shift ? '>' : '.');
        case 0x38: return QChar(shift ? '?' : '/');
        default: return QChar();
    }
}
}  // namespace

WdaBackend::WdaBackend(QObject* parent) : ControlBackend(parent) {
    typeTimer_.setSingleShot(true);
    typeTimer_.setInterval(60);
    connect(&typeTimer_, &QTimer::timeout, this, &WdaBackend::flushTyped);
}

WdaBackend::~WdaBackend() { stop(); }

control::Capabilities WdaBackend::capabilities() const {
    control::Capabilities c;
    c.maxTouches = 5;
    c.keyboard = true;
    c.textPaste = true;
    c.scroll = true;
    c.typicalLatencyMs = 250;
    return c;
}

bool WdaBackend::start() {
    stop();
    if (udid_.isEmpty()) {
        setState(control::BackendState::Error, tr("Chưa có iPhone nào được chọn"));
        return false;
    }
    running_ = true;
    setState(control::BackendState::Connecting, tr("Đang kết nối WebDriverAgent ở cổng %1…").arg(port_));
    worker_ = std::thread([this] { workerLoop(); });
    post([this] {
        if (ensureSession())
            setState(control::BackendState::Ready, tr("WDA phiên %1").arg(QString::fromStdString(session_.substr(0, 8))));
        else
            setState(control::BackendState::Error,
                     tr("Không kết nối được WebDriverAgent (cổng %1). Hãy khởi chạy WDA — xem hướng dẫn điều khiển.")
                         .arg(port_));
    });
    return true;
}

void WdaBackend::stop() {
    running_ = false;
    qcv_.notify_all();
    if (worker_.joinable()) worker_.join();
    {
        std::lock_guard<std::mutex> lk(qm_);
        jobs_.clear();
    }
    fingers_.clear();
    lifted_.clear();
    setState(control::BackendState::Disabled, {});
}

void WdaBackend::post(std::function<void()> job) {
    if (!running_) return;
    {
        std::lock_guard<std::mutex> lk(qm_);
        if (jobs_.size() > 64) jobs_.pop_front();  // never build an unbounded backlog of gestures
        jobs_.push_back(std::move(job));
    }
    qcv_.notify_one();
}

void WdaBackend::workerLoop() {
    while (running_) {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> lk(qm_);
            qcv_.wait_for(lk, std::chrono::milliseconds(500), [&] { return !running_ || !jobs_.empty(); });
            if (jobs_.empty()) continue;
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }
        job();
    }
    if (conn_) conn_->close();
    conn_.reset();
    session_.clear();
}

bool WdaBackend::httpOnce(const char* method, const std::string& path, const std::string& body, HttpResult& out) {
    if (!conn_) {
        conn_ = makeUsbmuxTransport(udid_.toStdString(), static_cast<uint16_t>(port_));
        std::string err;
        if (!conn_->open(&err)) {
            conn_.reset();
            return false;
        }
    }
    std::string req = std::string(method) + " " + path + " HTTP/1.1\r\nHost: localhost\r\nConnection: keep-alive\r\n";
    if (!body.empty())
        req += "Content-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) + "\r\n";
    req += "\r\n" + body;
    if (!conn_->writeAll(reinterpret_cast<const uint8_t*>(req.data()), req.size())) return false;

    std::string buf;
    uint8_t chunk[16384];
    size_t headerEnd = std::string::npos;
    for (int waited = 0; headerEnd == std::string::npos; ) {
        const int n = conn_->read(chunk, sizeof(chunk), 100);
        if (n < 0) return false;
        if (n == 0 && (waited += 100) > 30000) return false;
        buf.append(reinterpret_cast<char*>(chunk), static_cast<size_t>(std::max(n, 0)));
        headerEnd = buf.find("\r\n\r\n");
    }
    const std::string head = buf.substr(0, headerEnd);
    std::string rest = buf.substr(headerEnd + 4);
    out.status = std::atoi(head.c_str() + (head.find(' ') == std::string::npos ? 0 : head.find(' ') + 1));
    std::string lower = head;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    auto readMore = [&](std::string& into) {
        const int n = conn_->read(chunk, sizeof(chunk), 5000);
        if (n <= 0) return false;
        into.append(reinterpret_cast<char*>(chunk), static_cast<size_t>(n));
        return true;
    };

    const size_t cl = lower.find("content-length:");
    if (cl != std::string::npos) {
        const size_t len = static_cast<size_t>(std::strtoull(head.c_str() + cl + 15, nullptr, 10));
        while (rest.size() < len)
            if (!readMore(rest)) return false;
        out.body = rest.substr(0, len);
        return true;
    }
    if (lower.find("transfer-encoding: chunked") != std::string::npos) {
        std::string body2;
        size_t pos = 0;
        for (;;) {
            size_t eol;
            while ((eol = rest.find("\r\n", pos)) == std::string::npos)
                if (!readMore(rest)) return false;
            const size_t size = static_cast<size_t>(std::strtoull(rest.c_str() + pos, nullptr, 16));
            pos = eol + 2;
            if (size == 0) break;
            while (rest.size() < pos + size + 2)
                if (!readMore(rest)) return false;
            body2.append(rest, pos, size);
            pos += size + 2;
        }
        out.body = body2;
        return true;
    }
    // Connection: close style response.
    while (readMore(rest)) {
    }
    out.body = rest;
    conn_.reset();
    return true;
}

WdaBackend::HttpResult WdaBackend::http(const char* method, const std::string& path, const std::string& body) {
    HttpResult r;
    if (httpOnce(method, path, body, r)) return r;
    conn_.reset();  // stale keep-alive connection: retry once on a fresh one
    if (httpOnce(method, path, body, r)) return r;
    conn_.reset();
    r.status = 0;
    return r;
}

bool WdaBackend::ensureSession() {
    if (!session_.empty()) return true;
    if (http("GET", "/status", {}).status != 200) return false;
    QJsonObject caps{{"alwaysMatch", QJsonObject{{"waitForIdleTimeout", 0}, {"shouldUseCompactResponses", true}}}};
    const HttpResult r = http("POST", "/session", json(QJsonObject{{"capabilities", caps}}));
    if (r.status != 200) return false;
    const QJsonObject o = QJsonDocument::fromJson(QByteArray::fromStdString(r.body)).object();
    QString sid = o.value("sessionId").toString();
    if (sid.isEmpty()) sid = o.value("value").toObject().value("sessionId").toString();
    if (sid.isEmpty()) return false;
    session_ = sid.toStdString();
    // WDA waits for the app to become idle before every action by default:
    // that alone can add hundreds of milliseconds.
    http("POST", "/session/" + session_ + "/appium/settings",
         json(QJsonObject{{"settings", QJsonObject{{"waitForIdleTimeout", 0}, {"animationCoolOffTimeout", 0}}}}));
    PCM_INFO(kLog, "session {}", session_);
    return true;
}

void WdaBackend::setScreenGeometry(double widthPt, double heightPt) {
    widthPt_ = widthPt;
    heightPt_ = heightPt;
}

void WdaBackend::touch(const control::TouchCmd& cmd) {
    if (state() != control::BackendState::Ready) return;
    const qint64 t = QDateTime::currentMSecsSinceEpoch();
    const Sample s{t, cmd.p.x * widthPt_.load(), cmd.p.y * heightPt_.load()};
    switch (cmd.phase) {
        case control::TouchPhase::Down:
            fingers_[cmd.slot] = {s};
            lifted_.remove(cmd.slot);
            break;
        case control::TouchPhase::Move:
            if (fingers_.contains(cmd.slot)) fingers_[cmd.slot].append(s);
            break;
        case control::TouchPhase::Up:
            if (!fingers_.contains(cmd.slot)) return;
            fingers_[cmd.slot].append(s);
            lifted_.insert(cmd.slot);
            // Execute once every finger of this gesture has lifted.
            if (lifted_.size() == fingers_.size()) {
                auto gesture = fingers_;
                fingers_.clear();
                lifted_.clear();
                post([this, gesture] { performGesture(gesture); });
            }
            break;
    }
}

void WdaBackend::performGesture(QHash<int, QVector<Sample>> fingers) {
    if (!ensureSession()) return;
    QJsonArray sources;
    qint64 t0 = std::numeric_limits<qint64>::max();
    for (const auto& path : fingers) t0 = std::min(t0, path.front().tMs);
    int n = 0;
    for (auto it = fingers.cbegin(); it != fingers.cend(); ++it) {
        const auto& path = it.value();
        QJsonArray actions;
        const qint64 lead = path.front().tMs - t0;
        actions.append(QJsonObject{{"type", "pointerMove"}, {"duration", 0},
                                   {"x", std::round(path.front().x)}, {"y", std::round(path.front().y)}});
        if (lead > 0) actions.append(QJsonObject{{"type", "pause"}, {"duration", lead}});
        actions.append(QJsonObject{{"type", "pointerDown"}, {"button", 0}});
        // Keep at most 8 waypoints with their real timing.
        const int stride = std::max(1, static_cast<int>(path.size() - 1) / 8);
        qint64 prevT = path.front().tMs;
        for (int i = stride; i < path.size(); i += stride) {
            const bool last = i >= path.size() - stride;
            const auto& s = last ? path.back() : path[i];
            actions.append(QJsonObject{{"type", "pointerMove"},
                                       {"duration", std::max<qint64>(10, s.tMs - prevT)},
                                       {"x", std::round(s.x)}, {"y", std::round(s.y)}});
            prevT = s.tMs;
            if (last) break;
        }
        if (path.size() == 1 || path.back().tMs - path.front().tMs < 40)
            actions.append(QJsonObject{{"type", "pause"}, {"duration", 40}});
        actions.append(QJsonObject{{"type", "pointerUp"}, {"button", 0}});
        sources.append(QJsonObject{{"type", "pointer"},
                                   {"id", QStringLiteral("finger%1").arg(++n)},
                                   {"parameters", QJsonObject{{"pointerType", "touch"}}},
                                   {"actions", actions}});
    }
    const HttpResult r = http("POST", "/session/" + session_ + "/actions", json(QJsonObject{{"actions", sources}}));
    if (r.status != 200) {
        PCM_WARN(kLog, "actions failed ({}): {}", r.status, r.body.substr(0, 200));
        if (r.status == 404) session_.clear();  // session expired, recreate next time
    }
}

void WdaBackend::scroll(control::NormPoint at, int vSteps, int /*hSteps*/) {
    if (state() != control::BackendState::Ready || vSteps == 0) return;
    const double h = heightPt_.load();
    const double dist = std::min(0.6 * h, 0.12 * h * std::abs(vSteps));
    const double x = at.x * widthPt_.load(), y = at.y * h;
    const double y2 = std::clamp(y + (vSteps > 0 ? dist : -dist), 5.0, h - 5.0);
    const qint64 t = QDateTime::currentMSecsSinceEpoch();
    QHash<int, QVector<Sample>> g;
    g[0] = {Sample{t, x, y}, Sample{t + 150, x, y2}};
    post([this, g] { performGesture(g); });
}

void WdaBackend::key(uint8_t usage, bool down) {
    if (usage == hid::kLeftShift || usage == hid::kRightShift) {
        shift_ = down;
        return;
    }
    if (!down) return;
    const QChar c = charForUsage(usage, shift_);
    if (c.isNull()) return;
    typed_.append(c);
    typeTimer_.start();
}

void WdaBackend::flushTyped() {
    if (typed_.isEmpty()) return;
    typeText(typed_);
    typed_.clear();
}

bool WdaBackend::typeText(const QString& text) {
    if (state() != control::BackendState::Ready) return false;
    const std::string body = json(QJsonObject{{"value", QJsonArray{text}}});
    post([this, body] {
        if (!ensureSession()) return;
        const auto r = http("POST", "/session/" + session_ + "/wda/keys", body);
        if (r.status != 200) PCM_WARN(kLog, "keys failed ({})", r.status);
    });
    return true;
}

void WdaBackend::systemAction(control::SystemAction a) {
    if (state() != control::BackendState::Ready) return;
    using control::SystemAction;
    auto button = [this](const char* name) {
        const std::string body = json(QJsonObject{{"name", name}});
        post([this, body] {
            if (ensureSession()) http("POST", "/session/" + session_ + "/wda/pressButton", body);
        });
    };
    auto swipe = [this](double x1, double y1, double x2, double y2) {
        const double w = widthPt_.load(), h = heightPt_.load();
        const qint64 t = QDateTime::currentMSecsSinceEpoch();
        QHash<int, QVector<Sample>> g;
        g[0] = {Sample{t, x1 * w, y1 * h}, Sample{t + 250, x2 * w, y2 * h}};
        post([this, g] { performGesture(g); });
    };
    switch (a) {
        case SystemAction::Home: post([this] { http("POST", "/wda/homescreen", "{}"); }); break;
        case SystemAction::VolumeUp: button("volumeUp"); break;
        case SystemAction::VolumeDown: button("volumeDown"); break;
        case SystemAction::ControlCenter: swipe(0.92, 0.005, 0.92, 0.4); break;
        case SystemAction::NotificationCenter: swipe(0.3, 0.005, 0.3, 0.5); break;
        case SystemAction::AppSwitcher: swipe(0.5, 0.995, 0.5, 0.6); break;
        case SystemAction::Spotlight: swipe(0.5, 0.35, 0.5, 0.6); break;
        case SystemAction::Back: swipe(0.005, 0.5, 0.6, 0.5); break;
        case SystemAction::PlayPause: break;
    }
}

void WdaBackend::releaseAll() {
    fingers_.clear();
    lifted_.clear();
}

}  // namespace pcm
