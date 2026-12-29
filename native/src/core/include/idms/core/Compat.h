#ifndef IDMS_CORE_COMPAT_H_
#define IDMS_CORE_COMPAT_H_

#include <cstddef>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

namespace idms {
namespace core {

// ---------------------------------------------------------------------------
// C++11 std::make_unique replacement (single object + dynamic array support)
// ---------------------------------------------------------------------------
template <typename T>
struct UniqueIf {
    typedef std::unique_ptr<T> SingleObject;
};

template <typename T>
struct UniqueIf<T[]> {
    typedef std::unique_ptr<T[]> UnknownBound;
};

template <typename T, std::size_t N>
struct UniqueIf<T[N]> {
    typedef void KnownBound;
};

template <typename T, typename... Args>
typename UniqueIf<T>::SingleObject MakeUnique(Args&&... args) {
    return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}

template <typename T>
typename UniqueIf<T>::UnknownBound MakeUnique(std::size_t count) {
    typedef typename std::remove_extent<T>::type ElementType;
    return std::unique_ptr<T>(new ElementType[count]());
}

template <typename T, typename... Args>
typename UniqueIf<T>::KnownBound MakeUnique(Args&&...) = delete;

// ---------------------------------------------------------------------------
// C++11 std::clamp replacement
// ---------------------------------------------------------------------------
template <typename T>
const T& Clamp(const T& value, const T& low, const T& high) {
    if (value < low) {
        return low;
    }
    if (high < value) {
        return high;
    }
    return value;
}

// ---------------------------------------------------------------------------
// Mixin bases to express ownership / copying intent explicitly
// ---------------------------------------------------------------------------
class NonCopyable {
protected:
    NonCopyable() = default;
    ~NonCopyable() = default;

    NonCopyable(const NonCopyable&) = delete;
    NonCopyable& operator=(const NonCopyable&) = delete;

    NonCopyable(NonCopyable&&) = default;
    NonCopyable& operator=(NonCopyable&&) = default;
};

class NonMovable : public NonCopyable {
protected:
    NonMovable() = default;
    ~NonMovable() = default;

    NonMovable(NonMovable&&) = delete;
    NonMovable& operator=(NonMovable&&) = delete;
};

// ---------------------------------------------------------------------------
// RAII ScopeExit guard for deterministic cleanup on normal exit or exception
// ---------------------------------------------------------------------------
class ScopeExit {
public:
    explicit ScopeExit(std::function<void()> cleanup)
        : cleanup_(std::move(cleanup)), active_(true) {}

    ScopeExit(ScopeExit&& other) noexcept
        : cleanup_(std::move(other.cleanup_)), active_(other.active_) {
        other.active_ = false;
    }

    ScopeExit(const ScopeExit&) = delete;
    ScopeExit& operator=(const ScopeExit&) = delete;
    ScopeExit& operator=(ScopeExit&&) = delete;

    ~ScopeExit() noexcept {
        if (active_ && cleanup_) {
            try {
                cleanup_();
            } catch (...) {
                // Destructors must never emit exceptions.
            }
        }
    }

    void Dismiss() noexcept {
        active_ = false;
    }

private:
    std::function<void()> cleanup_;
    bool active_;
};

inline ScopeExit MakeScopeExit(std::function<void()> cleanup) {
    return ScopeExit(std::move(cleanup));
}

// ---------------------------------------------------------------------------
// Explicit unused-parameter marker (replaces C++17 [[maybe_unused]])
// ---------------------------------------------------------------------------
template <typename T>
inline void Unused(const T&) noexcept {}

}  // namespace core
}  // namespace idms

#endif  // IDMS_CORE_COMPAT_H_
