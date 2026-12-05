#include "Transport.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using socket_t = SOCKET;
#define PCM_INVALID_SOCKET INVALID_SOCKET
#define pcm_close_socket closesocket
#else
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using socket_t = int;
#define PCM_INVALID_SOCKET (-1)
#define pcm_close_socket ::close
#endif

#include <algorithm>
#include <cstring>

namespace pcm {
namespace {

class TcpTransport final : public ITransport {
public:
    TcpTransport(std::string host, uint16_t port) : host_(std::move(host)), port_(port) {
#ifdef _WIN32
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    }
    ~TcpTransport() override {
        close();
#ifdef _WIN32
        WSACleanup();
#endif
    }

    bool open(std::string* error) override {
        close();
        addrinfo hints{};
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        addrinfo* res = nullptr;
        if (getaddrinfo(host_.c_str(), std::to_string(port_).c_str(), &hints, &res) != 0) {
            if (error) *error = "cannot resolve " + host_;
            return false;
        }
        for (addrinfo* a = res; a; a = a->ai_next) {
            socket_t s = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
            if (s == PCM_INVALID_SOCKET) continue;
            if (::connect(s, a->ai_addr, static_cast<int>(a->ai_addrlen)) == 0) {
                int one = 1;
                setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof(one));
                int rcv = 4 * 1024 * 1024;
                setsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&rcv), sizeof(rcv));
                sock_ = s;
                break;
            }
            pcm_close_socket(s);
        }
        freeaddrinfo(res);
        if (sock_ == PCM_INVALID_SOCKET) {
            if (error) *error = "connect to " + host_ + ":" + std::to_string(port_) + " failed";
            return false;
        }
        return true;
    }

    void close() override {
        if (sock_ != PCM_INVALID_SOCKET) {
            pcm_close_socket(sock_);
            sock_ = PCM_INVALID_SOCKET;
        }
    }

    int read(uint8_t* buf, size_t cap, int timeoutMs) override {
        if (sock_ == PCM_INVALID_SOCKET) return -1;
        fd_set rd;
        FD_ZERO(&rd);
        FD_SET(sock_, &rd);
        timeval tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
        const int r = ::select(static_cast<int>(sock_ + 1), &rd, nullptr, nullptr, &tv);
        if (r == 0) return 0;
        if (r < 0) return -1;
        const int n = static_cast<int>(::recv(sock_, reinterpret_cast<char*>(buf),
                                              static_cast<int>(std::min<size_t>(cap, 1 << 30)), 0));
        return n > 0 ? n : -1;
    }

    bool writeAll(const uint8_t* data, size_t size) override {
        size_t off = 0;
        while (off < size) {
            const int n = static_cast<int>(::send(sock_, reinterpret_cast<const char*>(data + off),
                                                  static_cast<int>(std::min<size_t>(size - off, 1 << 20)), 0));
            if (n <= 0) return false;
            off += static_cast<size_t>(n);
        }
        return true;
    }

    std::string describe() const override { return "tcp:" + host_ + ":" + std::to_string(port_); }

private:
    std::string host_;
    uint16_t port_;
    socket_t sock_ = PCM_INVALID_SOCKET;
};

}  // namespace

std::unique_ptr<ITransport> makeTcpTransport(const std::string& host, uint16_t port) {
    return std::make_unique<TcpTransport>(host, port);
}

}  // namespace pcm
