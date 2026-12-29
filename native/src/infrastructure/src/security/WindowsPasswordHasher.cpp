#include "idms/infra/security/WindowsPasswordHasher.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <bcrypt.h>

#include "idms/core/Compat.h"

namespace idms {
namespace infra {

using idms::core::ErrorCode;
using idms::core::MakeScopeExit;
using idms::core::Result;

namespace {

class AlgHandleGuard : public idms::core::NonCopyable {
public:
    explicit AlgHandleGuard(BCRYPT_ALG_HANDLE h = nullptr) noexcept : handle_(h) {}
    ~AlgHandleGuard() noexcept {
        if (handle_ != nullptr) {
            ::BCryptCloseAlgorithmProvider(handle_, 0UL);
        }
    }
    BCRYPT_ALG_HANDLE Get() const noexcept { return handle_; }
    BCRYPT_ALG_HANDLE* Out() noexcept { return &handle_; }

private:
    BCRYPT_ALG_HANDLE handle_;
};

}  // namespace

Result<HashedPassword> WindowsPasswordHasher::HashPassword(const std::string& plaintext,
                                                           int iterations) const {
    if (plaintext.empty()) {
        return Result<HashedPassword>::Err(ErrorCode::InvalidArgument,
                                           "Password cannot be empty.");
    }
    const int safeIterations = (iterations < 10000) ? 100000 : iterations;

    std::vector<std::uint8_t> salt(kSaltBytes, 0U);
    const NTSTATUS rngStatus = ::BCryptGenRandom(
        nullptr,
        salt.data(),
        static_cast<ULONG>(salt.size()),
        BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (!BCRYPT_SUCCESS(rngStatus)) {
        return Result<HashedPassword>::Err(
            ErrorCode::InternalError,
            "BCryptGenRandom failed generating password salt.");
    }

    auto derived = DeriveKey(plaintext, salt, safeIterations);
    if (derived.IsError()) {
        return Result<HashedPassword>::Err(derived.GetError());
    }

    HashedPassword out;
    out.hash = derived.TakeValue();
    out.salt = std::move(salt);
    out.iterations = safeIterations;
    return Result<HashedPassword>::Ok(std::move(out));
}

bool WindowsPasswordHasher::VerifyPassword(const std::string& plaintext,
                                           const std::vector<std::uint8_t>& expectedHash,
                                           const std::vector<std::uint8_t>& salt,
                                           int iterations) const {
    if (plaintext.empty() || expectedHash.empty() || salt.empty() || iterations <= 0) {
        return false;
    }
    auto derived = DeriveKey(plaintext, salt, iterations);
    if (derived.IsError()) {
        return false;
    }
    return ConstantTimeEquals(derived.Value(), expectedHash);
}

Result<std::vector<std::uint8_t>> WindowsPasswordHasher::DeriveKey(
    const std::string& plaintext,
    const std::vector<std::uint8_t>& salt,
    int iterations) {
    AlgHandleGuard alg;
    const NTSTATUS openStatus = ::BCryptOpenAlgorithmProvider(
        alg.Out(),
        BCRYPT_SHA256_ALGORITHM,
        nullptr,
        BCRYPT_ALG_HANDLE_HMAC_FLAG);
    if (!BCRYPT_SUCCESS(openStatus)) {
        return Result<std::vector<std::uint8_t>>::Err(
            ErrorCode::InternalError,
            "BCryptOpenAlgorithmProvider(SHA256 HMAC) failed.");
    }

    std::vector<std::uint8_t> derived(kHashBytes, 0U);
    std::vector<std::uint8_t> pwdBytes(plaintext.begin(), plaintext.end());
    auto scrubPwd = MakeScopeExit([&pwdBytes]() {
        if (!pwdBytes.empty()) {
            ::SecureZeroMemory(pwdBytes.data(), pwdBytes.size());
        }
    });

    const NTSTATUS deriveStatus = ::BCryptDeriveKeyPBKDF2(
        alg.Get(),
        pwdBytes.empty() ? nullptr : pwdBytes.data(),
        static_cast<ULONG>(pwdBytes.size()),
        const_cast<PUCHAR>(salt.data()),
        static_cast<ULONG>(salt.size()),
        static_cast<ULONGLONG>(iterations),
        derived.data(),
        static_cast<ULONG>(derived.size()),
        0UL);
    if (!BCRYPT_SUCCESS(deriveStatus)) {
        return Result<std::vector<std::uint8_t>>::Err(
            ErrorCode::InternalError,
            "BCryptDeriveKeyPBKDF2 failed.");
    }

    return Result<std::vector<std::uint8_t>>::Ok(std::move(derived));
}

bool WindowsPasswordHasher::ConstantTimeEquals(const std::vector<std::uint8_t>& a,
                                               const std::vector<std::uint8_t>& b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    unsigned char diff = 0U;
    for (std::size_t i = 0U; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    }
    return diff == 0U;
}

}  // namespace infra
}  // namespace idms
