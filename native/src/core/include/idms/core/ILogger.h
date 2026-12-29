#ifndef IDMS_CORE_ILOGGER_H_
#define IDMS_CORE_ILOGGER_H_

#include <cstdint>
#include <string>
#include <vector>

namespace idms {
namespace core {

// Note: Mixed-case enum names intentionally avoid Win32 ERROR macro collision.
enum class LogLevel {
    Trace = 0,
    Debug = 1,
    Info = 2,
    Warning = 3,
    Error = 4,
    Critical = 5,
    Off = 6
};

inline const char* LogLevelToString(LogLevel level) noexcept {
    switch (level) {
        case LogLevel::Trace:    return "TRACE";
        case LogLevel::Debug:    return "DEBUG";
        case LogLevel::Info:     return "INFO";
        case LogLevel::Warning:  return "WARN";
        case LogLevel::Error:    return "ERROR";
        case LogLevel::Critical: return "CRITICAL";
        case LogLevel::Off:      return "OFF";
        default:                 return "UNKNOWN";
    }
}

struct LogRecord {
    std::uint64_t sequence;
    std::int64_t timestampMs;
    std::uint64_t threadId;
    LogLevel level;
    std::string component;
    std::string message;
    std::string correlationId;
};

// Pure interface so Domain/Application services remain decoupled from Singleton.
class ILogger {
public:
    virtual ~ILogger() = default;

    virtual void Log(LogLevel level,
                     const std::string& component,
                     const std::string& message,
                     const std::string& correlationId = std::string()) = 0;

    virtual void SetMinLevel(LogLevel level) noexcept = 0;
    virtual LogLevel GetMinLevel() const noexcept = 0;

    virtual std::vector<LogRecord> GetRecentRecords(std::size_t maxCount) const = 0;
    virtual void Flush() = 0;
};

}  // namespace core
}  // namespace idms

#endif  // IDMS_CORE_ILOGGER_H_
