#ifndef IDMS_CORE_ERROR_H_
#define IDMS_CORE_ERROR_H_

#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "idms/core/Compat.h"

namespace idms {
namespace core {

enum class ErrorCode {
    None = 0,
    InvalidArgument,
    InvalidState,
    NotFound,
    AlreadyExists,
    Unauthorized,
    Forbidden,
    AccountLocked,
    Timeout,
    QueueClosed,
    QueueFull,
    ConnectionFailed,
    ProtocolError,
    PersistenceError,
    ConfigurationError,
    IoError,
    Cancelled,
    InternalError
};

inline const char* ErrorCodeToString(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::None:               return "NONE";
        case ErrorCode::InvalidArgument:    return "INVALID_ARGUMENT";
        case ErrorCode::InvalidState:       return "INVALID_STATE";
        case ErrorCode::NotFound:           return "NOT_FOUND";
        case ErrorCode::AlreadyExists:      return "ALREADY_EXISTS";
        case ErrorCode::Unauthorized:       return "UNAUTHORIZED";
        case ErrorCode::Forbidden:          return "FORBIDDEN";
        case ErrorCode::AccountLocked:      return "ACCOUNT_LOCKED";
        case ErrorCode::Timeout:            return "TIMEOUT";
        case ErrorCode::QueueClosed:        return "QUEUE_CLOSED";
        case ErrorCode::QueueFull:          return "QUEUE_FULL";
        case ErrorCode::ConnectionFailed:   return "CONNECTION_FAILED";
        case ErrorCode::ProtocolError:      return "PROTOCOL_ERROR";
        case ErrorCode::PersistenceError:   return "PERSISTENCE_ERROR";
        case ErrorCode::ConfigurationError: return "CONFIGURATION_ERROR";
        case ErrorCode::IoError:            return "IO_ERROR";
        case ErrorCode::Cancelled:          return "CANCELLED";
        case ErrorCode::InternalError:      return "INTERNAL_ERROR";
        default:                            return "UNKNOWN";
    }
}

struct Error {
    ErrorCode code;
    std::string message;
    std::string context;

    Error() : code(ErrorCode::None) {}

    Error(ErrorCode c, std::string msg, std::string ctx = std::string())
        : code(c), message(std::move(msg)), context(std::move(ctx)) {}

    bool HasError() const noexcept {
        return code != ErrorCode::None;
    }

    std::string Format() const {
        std::string out("[");
        out.append(ErrorCodeToString(code));
        out.append("] ");
        out.append(message);
        if (!context.empty()) {
            out.append(" (context: ");
            out.append(context);
            out.append(")");
        }
        return out;
    }
};

// ---------------------------------------------------------------------------
// Scoped exception hierarchy translated cleanly at thread/UI boundaries
// ---------------------------------------------------------------------------
class IdmsException : public std::runtime_error {
public:
    IdmsException(ErrorCode code, const std::string& message,
                  const std::string& context = std::string())
        : std::runtime_error(message),
          error_(code, message, context) {}

    const Error& GetError() const noexcept {
        return error_;
    }

    ErrorCode GetCode() const noexcept {
        return error_.code;
    }

private:
    Error error_;
};

class DomainException : public IdmsException {
public:
    DomainException(ErrorCode code, const std::string& message,
                    const std::string& context = std::string())
        : IdmsException(code, message, context) {}
};

class PersistenceException : public IdmsException {
public:
    PersistenceException(const std::string& message,
                         const std::string& context = std::string())
        : IdmsException(ErrorCode::PersistenceError, message, context) {}
};

class ProtocolException : public IdmsException {
public:
    ProtocolException(ErrorCode code, const std::string& message,
                      const std::string& context = std::string())
        : IdmsException(code, message, context) {}
};

class SecurityException : public IdmsException {
public:
    SecurityException(ErrorCode code, const std::string& message,
                      const std::string& context = std::string())
        : IdmsException(code, message, context) {}
};

class ConfigurationException : public IdmsException {
public:
    ConfigurationException(const std::string& message,
                           const std::string& context = std::string())
        : IdmsException(ErrorCode::ConfigurationError, message, context) {}
};

// ---------------------------------------------------------------------------
// C++11 Result<T> discriminated outcome wrapper (move-only friendly).
// Design note: uses std::unique_ptr<T> rather than raw aligned_storage to
// guarantee zero strict-aliasing UB across MSVC /W4 and GCC/Clang C++11 while
// supporting move-only and non-default-constructible boundary types.
// ---------------------------------------------------------------------------
template <typename T>
class Result {
public:
    static Result<T> Ok(T value) {
        return Result<T>(MakeUnique<T>(std::move(value)));
    }

    static Result<T> Err(ErrorCode code, std::string message,
                         std::string context = std::string()) {
        return Result<T>(Error(code, std::move(message), std::move(context)));
    }

    static Result<T> Err(Error error) {
        return Result<T>(std::move(error));
    }

    Result(Result&& other) noexcept = default;
    Result& operator=(Result&& other) noexcept = default;

    Result(const Result&) = delete;
    Result& operator=(const Result&) = delete;

    bool IsOk() const noexcept {
        return value_ != nullptr;
    }

    bool IsError() const noexcept {
        return value_ == nullptr;
    }

    explicit operator bool() const noexcept {
        return IsOk();
    }

    const T& Value() const {
        if (!value_) {
            throw IdmsException(error_.code, "Attempted to read value from failed Result: " + error_.message, error_.context);
        }
        return *value_;
    }

    T& Value() {
        if (!value_) {
            throw IdmsException(error_.code, "Attempted to read value from failed Result: " + error_.message, error_.context);
        }
        return *value_;
    }

    T TakeValue() {
        if (!value_) {
            throw IdmsException(error_.code, "Attempted to move value from failed Result: " + error_.message, error_.context);
        }
        T moved(std::move(*value_));
        value_.reset();
        return moved;
    }

    const Error& GetError() const noexcept {
        return error_;
    }

private:
    explicit Result(std::unique_ptr<T> value)
        : value_(std::move(value)), error_() {}

    explicit Result(Error error)
        : value_(), error_(std::move(error)) {}

    std::unique_ptr<T> value_;
    Error error_;
};

template <>
class Result<void> {
public:
    static Result<void> Ok() {
        return Result<void>(true, Error());
    }

    static Result<void> Err(ErrorCode code, std::string message,
                            std::string context = std::string()) {
        return Result<void>(false, Error(code, std::move(message), std::move(context)));
    }

    static Result<void> Err(Error error) {
        return Result<void>(false, std::move(error));
    }

    bool IsOk() const noexcept {
        return ok_;
    }

    bool IsError() const noexcept {
        return !ok_;
    }

    explicit operator bool() const noexcept {
        return ok_;
    }

    const Error& GetError() const noexcept {
        return error_;
    }

private:
    Result(bool ok, Error error) : ok_(ok), error_(std::move(error)) {}

    bool ok_;
    Error error_;
};

}  // namespace core
}  // namespace idms

#endif  // IDMS_CORE_ERROR_H_
