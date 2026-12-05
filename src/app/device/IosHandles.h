// RAII wrappers around libimobiledevice / libplist C handles.
#pragma once

#include <libimobiledevice/libimobiledevice.h>
#include <libimobiledevice/lockdown.h>
#include <plist/plist.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>

namespace pcm::ios {

struct IdeviceDeleter {
    void operator()(std::remove_pointer_t<idevice_t>* d) const {
        if (d) idevice_free(d);
    }
};
struct LockdownDeleter {
    void operator()(std::remove_pointer_t<lockdownd_client_t>* c) const {
        if (c) lockdownd_client_free(c);
    }
};
using Device = std::unique_ptr<std::remove_pointer_t<idevice_t>, IdeviceDeleter>;
using Lockdown = std::unique_ptr<std::remove_pointer_t<lockdownd_client_t>, LockdownDeleter>;

class Plist {
public:
    Plist() = default;
    explicit Plist(plist_t p) : p_(p) {}
    ~Plist() { reset(); }
    Plist(const Plist&) = delete;
    Plist& operator=(const Plist&) = delete;
    Plist(Plist&& o) noexcept : p_(o.p_) { o.p_ = nullptr; }

    plist_t* out() {
        reset();
        return &p_;
    }
    plist_t get() const { return p_; }
    void reset() {
        if (p_) plist_free(p_);
        p_ = nullptr;
    }

private:
    plist_t p_ = nullptr;
};

inline std::optional<std::string> plistString(plist_t n) {
    if (!n || plist_get_node_type(n) != PLIST_STRING) return std::nullopt;
    uint64_t len = 0;
    // plist_get_string_ptr (libplist >= 2.2) avoids cross-CRT free() issues on Windows.
    const char* s = plist_get_string_ptr(n, &len);
    if (!s) return std::nullopt;
    return std::string(s, static_cast<size_t>(len));
}

inline std::optional<uint64_t> plistUInt(plist_t n) {
    if (!n || plist_get_node_type(n) != PLIST_UINT) return std::nullopt;
    uint64_t v = 0;
    plist_get_uint_val(n, &v);
    return v;
}

inline std::optional<bool> plistBool(plist_t n) {
    if (!n || plist_get_node_type(n) != PLIST_BOOLEAN) return std::nullopt;
    uint8_t v = 0;
    plist_get_bool_val(n, &v);
    return v != 0;
}

inline std::optional<double> plistNumber(plist_t n) {
    if (!n) return std::nullopt;
    if (plist_get_node_type(n) == PLIST_REAL) {
        double d = 0;
        plist_get_real_val(n, &d);
        return d;
    }
    if (auto u = plistUInt(n)) return static_cast<double>(*u);
    return std::nullopt;
}

inline const char* lockdownErrorText(lockdownd_error_t e) {
    switch (e) {
        case LOCKDOWN_E_SUCCESS: return "success";
        case LOCKDOWN_E_PASSWORD_PROTECTED: return "device is locked (passcode)";
        case LOCKDOWN_E_USER_DENIED_PAIRING: return "user tapped Don't Trust";
        case LOCKDOWN_E_PAIRING_DIALOG_RESPONSE_PENDING: return "waiting for Trust This Computer";
        case LOCKDOWN_E_INVALID_HOST_ID: return "pair record not accepted by device";
        case LOCKDOWN_E_PAIRING_FAILED: return "pairing failed";
        case LOCKDOWN_E_SSL_ERROR: return "TLS handshake failed";
        default: return "lockdown error";
    }
}

}  // namespace pcm::ios
