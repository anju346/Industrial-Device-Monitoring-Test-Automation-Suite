#include "idms/infra/protocols/WinsockTcpClient.h"

#include <cstdlib>
#include <mutex>

namespace idms {
namespace infra {

using idms::core::ErrorCode;
using idms::core::Result;

namespace {

class WsaSession {
public:
    static Result<void> Initialize() {
        static std::mutex mutex;
        static bool initialized = false;
        static int initError = 0;

        std::lock_guard<std::mutex> lock(mutex);
        if (!initialized) {
            WSADATA wsaData = {};
            initError = ::WSAStartup(MAKEWORD(2, 2), &wsaData);
            if (initError == 0) {
                initialized = true;
                static WsaCleanupGuard guard;
                idms::core::Unused(guard);
            }
        }
        if (initError != 0) {
            return Result<void>::Err(
                ErrorCode::IoError,
                "WSAStartup failed with code " + std::to_string(initError));
        }
        return Result<void>::Ok();
    }

private:
    struct WsaCleanupGuard {
        ~WsaCleanupGuard() noexcept {
            ::WSACleanup();
        }
    };
};

}  // namespace

WinsockTcpClient::WinsockTcpClient() noexcept
    : socket_(INVALID_SOCKET) {}

WinsockTcpClient::WinsockTcpClient(WinsockTcpClient&& other) noexcept
    : socket_(other.socket_) {
    other.socket_ = INVALID_SOCKET;
}

WinsockTcpClient& WinsockTcpClient::operator=(WinsockTcpClient&& other) noexcept {
    if (this != &other) {
        Disconnect();
        socket_ = other.socket_;
        other.socket_ = INVALID_SOCKET;
    }
    return *this;
}

WinsockTcpClient::~WinsockTcpClient() noexcept {
    Disconnect();
}

Result<void> WinsockTcpClient::EnsureWsaInitialized() {
    return WsaSession::Initialize();
}

bool WinsockTcpClient::ParseEndpoint(const std::string& endpoint,
                                     std::string& outHost,
                                     std::uint16_t& outPort) {
    const std::size_t colonPos = endpoint.rfind(':');
    if (colonPos == std::string::npos || colonPos == 0U || colonPos + 1U >= endpoint.size()) {
        return false;
    }
    outHost = endpoint.substr(0U, colonPos);
    const std::string portStr = endpoint.substr(colonPos + 1U);
    char* endPtr = nullptr;
    const long portVal = std::strtol(portStr.c_str(), &endPtr, 10);
    if (endPtr == nullptr || *endPtr != '\0' || portVal <= 0 || portVal > 65535) {
        return false;
    }
    outPort = static_cast<std::uint16_t>(portVal);
    return true;
}

Result<void> WinsockTcpClient::Connect(const std::string& endpoint, int timeoutMs) {
    Disconnect();

    auto wsaRes = EnsureWsaInitialized();
    if (wsaRes.IsError()) {
        return wsaRes;
    }

    std::string host;
    std::uint16_t port = 0U;
    if (!ParseEndpoint(endpoint, host, port)) {
        return Result<void>::Err(
            ErrorCode::InvalidArgument,
            "Invalid TCP endpoint format; expected host:port.",
            endpoint);
    }

    struct addrinfo hints = {};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    struct addrinfo* result = nullptr;
    const std::string portStr = std::to_string(static_cast<unsigned int>(port));
    const int gaiRc = ::getaddrinfo(host.c_str(), portStr.c_str(), &hints, &result);
    if (gaiRc != 0 || result == nullptr) {
        return Result<void>::Err(
            ErrorCode::ConnectionFailed,
            "DNS/address resolution failed for endpoint.",
            endpoint);
    }

    auto freeInfo = idms::core::MakeScopeExit([result]() {
        ::freeaddrinfo(result);
    });

    SOCKET sock = ::socket(result->ai_family, result->ai_socktype, result->ai_protocol);
    if (sock == INVALID_SOCKET) {
        return Result<void>::Err(
            ErrorCode::ConnectionFailed,
            "Failed to create Winsock TCP socket (WSA error " +
                std::to_string(::WSAGetLastError()) + ").",
            endpoint);
    }

    // Switch to non-blocking mode for bounded connect timeout.
    u_long nonBlocking = 1UL;
    ::ioctlsocket(sock, FIONBIO, &nonBlocking);

    const int connRc = ::connect(sock, result->ai_addr, static_cast<int>(result->ai_addrlen));
    if (connRc == SOCKET_ERROR) {
        const int wsaErr = ::WSAGetLastError();
        if (wsaErr != WSAEWOULDBLOCK) {
            ::closesocket(sock);
            return Result<void>::Err(
                ErrorCode::ConnectionFailed,
                "TCP connect failed immediately (WSA error " + std::to_string(wsaErr) + ").",
                endpoint);
        }

        fd_set writeSet;
        FD_ZERO(&writeSet);
        FD_SET(sock, &writeSet);
        struct timeval tv;
        tv.tv_sec = timeoutMs / 1000;
        tv.tv_usec = (timeoutMs % 1000) * 1000;

        const int selRc = ::select(0, nullptr, &writeSet, nullptr, &tv);
        if (selRc <= 0) {
            ::closesocket(sock);
            return Result<void>::Err(
                ErrorCode::Timeout,
                "TCP connect timed out.",
                endpoint);
        }

        int soErr = 0;
        int soErrLen = static_cast<int>(sizeof(soErr));
        ::getsockopt(sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soErr), &soErrLen);
        if (soErr != 0) {
            ::closesocket(sock);
            return Result<void>::Err(
                ErrorCode::ConnectionFailed,
                "TCP connect rejected (SO_ERROR " + std::to_string(soErr) + ").",
                endpoint);
        }
    }

    // Restore blocking mode with explicit recv/send timeouts.
    nonBlocking = 0UL;
    ::ioctlsocket(sock, FIONBIO, &nonBlocking);
    const DWORD timeoutDw = static_cast<DWORD>(timeoutMs > 0 ? timeoutMs : 2000);
    ::setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO,
                 reinterpret_cast<const char*>(&timeoutDw), static_cast<int>(sizeof(timeoutDw)));
    ::setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO,
                 reinterpret_cast<const char*>(&timeoutDw), static_cast<int>(sizeof(timeoutDw)));

    socket_ = sock;
    return Result<void>::Ok();
}

void WinsockTcpClient::Disconnect() noexcept {
    if (socket_ != INVALID_SOCKET) {
        ::shutdown(socket_, SD_BOTH);
        ::closesocket(socket_);
        socket_ = INVALID_SOCKET;
    }
}

bool WinsockTcpClient::IsConnected() const noexcept {
    return socket_ != INVALID_SOCKET;
}

Result<void> WinsockTcpClient::SendAll(const std::string& data) {
    if (socket_ == INVALID_SOCKET) {
        return Result<void>::Err(ErrorCode::InvalidState, "Socket is not connected.");
    }
    std::size_t totalSent = 0U;
    while (totalSent < data.size()) {
        const int sent = ::send(
            socket_,
            data.data() + totalSent,
            static_cast<int>(data.size() - totalSent),
            0);
        if (sent <= 0) {
            return Result<void>::Err(
                ErrorCode::IoError,
                "TCP send failed (WSA error " + std::to_string(::WSAGetLastError()) + ").");
        }
        totalSent += static_cast<std::size_t>(sent);
    }
    return Result<void>::Ok();
}

Result<std::string> WinsockTcpClient::ReceiveLine(int timeoutMs, std::size_t maxBytes) {
    if (socket_ == INVALID_SOCKET) {
        return Result<std::string>::Err(ErrorCode::InvalidState, "Socket is not connected.");
    }

    const DWORD timeoutDw = static_cast<DWORD>(timeoutMs > 0 ? timeoutMs : 2000);
    ::setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO,
                 reinterpret_cast<const char*>(&timeoutDw), static_cast<int>(sizeof(timeoutDw)));

    std::string line;
    line.reserve(256U);
    char ch = '\0';

    while (line.size() < maxBytes) {
        const int recvd = ::recv(socket_, &ch, 1, 0);
        if (recvd == 0) {
            Disconnect();
            return Result<std::string>::Err(ErrorCode::ConnectionFailed,
                                            "Remote device closed TCP connection.");
        }
        if (recvd < 0) {
            const int err = ::WSAGetLastError();
            if (err == WSAETIMEDOUT) {
                return Result<std::string>::Err(ErrorCode::Timeout, "TCP receive timed out.");
            }
            return Result<std::string>::Err(
                ErrorCode::IoError,
                "TCP receive failed (WSA error " + std::to_string(err) + ").");
        }
        if (ch == '\n') {
            break;
        }
        if (ch != '\r') {
            line.push_back(ch);
        }
    }
    return Result<std::string>::Ok(std::move(line));
}

}  // namespace infra
}  // namespace idms
