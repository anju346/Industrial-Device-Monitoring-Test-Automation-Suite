#ifndef IDMS_CORE_PLATFORM_HANDLES_H_
#define IDMS_CORE_PLATFORM_HANDLES_H_

#include <memory>

#include "idms/core/Compat.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace idms {
namespace core {

// ---------------------------------------------------------------------------
// RAII wrapper for Win32 HANDLE (safely ignores nullptr and INVALID_HANDLE_VALUE)
// ---------------------------------------------------------------------------
class UniqueHandle : public NonCopyable {
public:
    explicit UniqueHandle(HANDLE handle = nullptr) noexcept
        : handle_(Normalize(handle)) {}

    UniqueHandle(UniqueHandle&& other) noexcept
        : handle_(other.Release()) {}

    UniqueHandle& operator=(UniqueHandle&& other) noexcept {
        if (this != &other) {
            Reset(other.Release());
        }
        return *this;
    }

    ~UniqueHandle() noexcept {
        Reset();
    }

    HANDLE Get() const noexcept {
        return handle_;
    }

    explicit operator bool() const noexcept {
        return handle_ != nullptr;
    }

    HANDLE Release() noexcept {
        HANDLE temp = handle_;
        handle_ = nullptr;
        return temp;
    }

    void Reset(HANDLE handle = nullptr) noexcept {
        if (handle_ != nullptr) {
            ::CloseHandle(handle_);
        }
        handle_ = Normalize(handle);
    }

private:
    static HANDLE Normalize(HANDLE handle) noexcept {
        return (handle == INVALID_HANDLE_VALUE) ? nullptr : handle;
    }

    HANDLE handle_;
};

// ---------------------------------------------------------------------------
// RAII wrapper for Win32 HMODULE loaded via LoadLibraryW
// ---------------------------------------------------------------------------
class UniqueModule : public NonCopyable {
public:
    explicit UniqueModule(HMODULE module = nullptr) noexcept
        : module_(module) {}

    UniqueModule(UniqueModule&& other) noexcept
        : module_(other.Release()) {}

    UniqueModule& operator=(UniqueModule&& other) noexcept {
        if (this != &other) {
            Reset(other.Release());
        }
        return *this;
    }

    ~UniqueModule() noexcept {
        Reset();
    }

    HMODULE Get() const noexcept {
        return module_;
    }

    explicit operator bool() const noexcept {
        return module_ != nullptr;
    }

    HMODULE Release() noexcept {
        HMODULE temp = module_;
        module_ = nullptr;
        return temp;
    }

    void Reset(HMODULE module = nullptr) noexcept {
        if (module_ != nullptr) {
            ::FreeLibrary(module_);
        }
        module_ = module;
    }

private:
    HMODULE module_;
};

// ---------------------------------------------------------------------------
// Slim Reader/Writer Lock (fills C++11's lack of std::shared_mutex on Windows)
// ---------------------------------------------------------------------------
class SrwLock : public NonMovable {
public:
    SrwLock() noexcept {
        ::InitializeSRWLock(&lock_);
    }

    ~SrwLock() noexcept = default;

    void LockShared() noexcept {
        ::AcquireSRWLockShared(&lock_);
    }

    void UnlockShared() noexcept {
        ::ReleaseSRWLockShared(&lock_);
    }

    void LockExclusive() noexcept {
        ::AcquireSRWLockExclusive(&lock_);
    }

    void UnlockExclusive() noexcept {
        ::ReleaseSRWLockExclusive(&lock_);
    }

private:
    SRWLOCK lock_;
};

// ---------------------------------------------------------------------------
// Exception-safe scoped lock guards for SrwLock
// ---------------------------------------------------------------------------
class SharedLockGuard : public NonMovable {
public:
    explicit SharedLockGuard(SrwLock& lock) noexcept : lock_(lock) {
        lock_.LockShared();
    }

    ~SharedLockGuard() noexcept {
        lock_.UnlockShared();
    }

private:
    SrwLock& lock_;
};

class UniqueLockGuard : public NonMovable {
public:
    explicit UniqueLockGuard(SrwLock& lock) noexcept : lock_(lock) {
        lock_.LockExclusive();
    }

    ~UniqueLockGuard() noexcept {
        lock_.UnlockExclusive();
    }

private:
    SrwLock& lock_;
};

}  // namespace core
}  // namespace idms

#endif  // IDMS_CORE_PLATFORM_HANDLES_H_
