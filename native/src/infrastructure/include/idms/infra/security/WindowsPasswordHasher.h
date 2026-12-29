#ifndef IDMS_INFRA_WINDOWS_PASSWORD_HASHER_H_
#define IDMS_INFRA_WINDOWS_PASSWORD_HASHER_H_

#include <cstdint>
#include <string>
#include <vector>

#include "idms/core/Error.h"

namespace idms {
namespace infra {

struct HashedPassword {
    std::vector<std::uint8_t> hash;
    std::vector<std::uint8_t> salt;
    int iterations;

    HashedPassword() : iterations(100000) {}
};

// Pure interface for password hashing (Dependency Inversion for unit tests).
class IPasswordHasher {
public:
    virtual ~IPasswordHasher() = default;

    virtual idms::core::Result<HashedPassword> HashPassword(
        const std::string& plaintext,
        int iterations = 100000) const = 0;

    virtual bool VerifyPassword(const std::string& plaintext,
                                const std::vector<std::uint8_t>& expectedHash,
                                const std::vector<std::uint8_t>& salt,
                                int iterations) const = 0;
};

// Native Windows CNG (bcrypt.lib) PBKDF2-HMAC-SHA256 implementation.
// Zero third-party OpenSSL dependency; constant-time digest verification.
class WindowsPasswordHasher : public IPasswordHasher {
public:
    static const std::size_t kSaltBytes = 16U;
    static const std::size_t kHashBytes = 32U;

    idms::core::Result<HashedPassword> HashPassword(
        const std::string& plaintext,
        int iterations = 100000) const override;

    bool VerifyPassword(const std::string& plaintext,
                        const std::vector<std::uint8_t>& expectedHash,
                        const std::vector<std::uint8_t>& salt,
                        int iterations) const override;

private:
    static idms::core::Result<std::vector<std::uint8_t>> DeriveKey(
        const std::string& plaintext,
        const std::vector<std::uint8_t>& salt,
        int iterations);
    static bool ConstantTimeEquals(const std::vector<std::uint8_t>& a,
                                   const std::vector<std::uint8_t>& b) noexcept;
};

}  // namespace infra
}  // namespace idms

#endif  // IDMS_INFRA_WINDOWS_PASSWORD_HASHER_H_
