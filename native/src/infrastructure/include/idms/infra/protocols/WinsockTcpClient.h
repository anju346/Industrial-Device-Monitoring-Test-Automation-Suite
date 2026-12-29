#ifndef IDMS_INFRA_WINSOCK_TCP_CLIENT_H_
#define IDMS_INFRA_WINSOCK_TCP_CLIENT_H_

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <WinSock2.h>
#include <WS2tcpip.h>

#include <cstddef>
#include <cstdint>
#include <string>

#include "idms/core/Compat.h"
#include "idms/core/Error.h"

namespace idms {
namespace infra {

// ---------------------------------------------------------------------------
// RAII Winsock2 TCP Client (Windows-only, links ws2_32.lib).
// Parses "host:port" endpoints and provides timeout-bounded connect/send/recv.
// ---------------------------------------------------------------------------
class WinsockTcpClient : public idms::core::NonCopyable {
public:
    WinsockTcpClient() noexcept;
    WinsockTcpClient(WinsockTcpClient&& other) noexcept;
    WinsockTcpClient& operator=(WinsockTcpClient&& other) noexcept;
    ~WinsockTcpClient() noexcept;

    idms::core::Result<void> Connect(const std::string& endpoint, int timeoutMs = 2000);
    void Disconnect() noexcept;
    bool IsConnected() const noexcept;

    idms::core::Result<void> SendAll(const std::string& data);
    idms::core::Result<std::string> ReceiveLine(int timeoutMs = 2000,
                                                std::size_t maxBytes = 8192U);

    static bool ParseEndpoint(const std::string& endpoint,
                              std::string& outHost,
                              std::uint16_t& outPort);

private:
    static idms::core::Result<void> EnsureWsaInitialized();
    SOCKET socket_;
};

}  // namespace infra
}  // namespace idms

#endif  // IDMS_INFRA_WINSOCK_TCP_CLIENT_H_
